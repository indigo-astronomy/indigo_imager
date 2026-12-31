// The data of the accounting, without widgets: the times, and the semesters and projects of the agent.
#include "check.h"
#include "fake_agent.h"
#include "SchedulerAccounting.h"
#include "SchedulerHours.h"

#include <QSignalSpy>

static qint64 parsed(const QString& text, bool sign = false) {
	qint64 seconds = -1;
	return SchedulerHours::parse(text, &seconds, sign) ? seconds : -1;
}

void testHours() {
	CHECK_TEXT(SchedulerHours::text(0), "0h00");
	CHECK_TEXT(SchedulerHours::text(45000), "12h30");
	CHECK_TEXT(SchedulerHours::text(-2700), "-0h45");
	CHECK_TEXT(SchedulerHours::text(900, true), "+0h15");
	CHECK_TEXT(SchedulerHours::text(0, true), "0h00");
	CHECK_TEXT(SchedulerHours::text(3599), "1h00");
	CHECK_TEXT(SchedulerHours::text(100000 * 3600LL), "100000h00");

	CHECK_TEXT(SchedulerHours::decimal(45000), "12.5");
	CHECK_TEXT(SchedulerHours::decimal(36000), "10");
	CHECK_TEXT(SchedulerHours::decimal(0), "0");
	CHECK_TEXT(SchedulerHours::decimal(-5400), "-1.5");

	const QList<QPair<QString, qint64>> good = { { "12.5", 45000 }, { "12,5", 45000 }, { "12h30", 45000 }, { "12H30", 45000 }, { " 12h30m ", 45000 }, { "12:30", 45000 },
		{ "12h", 43200 }, { "12", 43200 }, { "0", 0 }, { "30m", 1800 }, { "90m", 5400 }, { "1h5", 3900 }, { ".5", 1800 }, { "3.", 10800 }, { "100000", 360000000 } };
	for (const auto& entry : good) CHECK(parsed(entry.first) == entry.second, "%s gives %lld", entry.first.toUtf8().constData(), parsed(entry.first));
	for (const char *text : { "", " ", "h", "m", "h30", "12h60", "12h30s", "1.5h", "abc", "1 2", "100001", "100000h01", "1e3", "inf", "nan", "-", "+", "--1", "1.2.3", "-1", "+1" }) {
		CHECK(parsed(text) == -1, "'%s' is taken", text);
	}
	CHECK(parsed("-1h30", true) == -5400);
	CHECK(parsed("+0h15", true) == 900);
	CHECK(parsed("-0h45", true) == -2700);
	CHECK(parsed("-1.5", true) == -5400);

	// what the agent reads from a request, and what the user reads and types again, is the same time
	int wrong = 0;
	for (qint64 seconds = 0; seconds < 200000; seconds += 7) {
		if (qRound64(SchedulerHours::decimal(seconds).toDouble() * 3600) != seconds) wrong++;
		if (seconds % 60 == 0 && parsed(SchedulerHours::text(seconds)) != seconds) wrong++;
	}
	CHECK(wrong == 0, "%d times change", wrong);
}

void testAccounting() {
	CHECK(SchedulerAccounting::handles("AGENT_SCHEDULER_ACCOUNTING"));
	CHECK(SchedulerAccounting::handles("AGENT_SCHEDULER_PROJECTS"));
	CHECK(SchedulerAccounting::handles("AGENT_SCHEDULER_PROJECT_P1"));
	CHECK(SchedulerAccounting::handles("AGENT_SCHEDULER_SEMESTER_2026_2"));
	CHECK(SchedulerAccounting::handles("AGENT_SCHEDULER_ADJUST"));
	CHECK(!SchedulerAccounting::handles("AGENT_SCHEDULER_TASKS"));
	CHECK(!SchedulerAccounting::handles("AGENT_SCHEDULER_TASK_1"));

	CHECK(SchedulerAccounting::semesterNameError("2026.2").isEmpty());
	for (const QString& name : { QString(), QString("2026 B"), QString("title"), QString("PROJECT"), QString("a_b"), QString(33, 'x') }) CHECK(!SchedulerAccounting::semesterNameError(name).isEmpty(), "%s", name.toUtf8().constData());
	CHECK(SchedulerAccounting::projectIdError(QString(56, 'x')).isEmpty());
	CHECK(!SchedulerAccounting::projectIdError(QString(57, 'x')).isEmpty());
	CHECK(!SchedulerAccounting::projectIdError("P 1").isEmpty());
	CHECK(SchedulerAccounting::titleError("M31 survey").isEmpty());
	CHECK(!SchedulerAccounting::titleError("a | b").isEmpty());
	// the limit is in bytes
	CHECK(SchedulerAccounting::titleError(QString(127, 'x')).isEmpty());
	CHECK(!SchedulerAccounting::titleError(QString(64, QChar(0x416))).isEmpty());

	FakeAgent agent;
	SchedulerAccounting accounting;
	agent.define = [&](const SchedulerProperty& property) { accounting.update(property); };
	agent.remove = [&](const QString& property) { accounting.remove(property); };
	agent.message = [&](const QString& property, const QString& text) { accounting.noteMessage(property, text); };
	QObject::connect(&accounting, &SchedulerAccounting::sendRequests, &agent, &FakeAgent::onRequests);
	int changes = 0;
	SchedulerAccountingChange last;
	QObject::connect(&accounting, &SchedulerAccounting::changed, [&](const SchedulerAccountingChange& change) { changes++; last = change; });
	accounting.setAgent("Scheduler Agent");
	changes = 0;
	CHECK(!accounting.isAvailable());

	// a burst is one change
	agent.fill();
	agent.defineAll();
	CHECK(changes == 0, "%d changes", changes);
	settle(150);
	CHECK(changes == 1, "%d changes", changes);
	CHECK(last.projects.size() == 6, "%d projects", last.projects.size());
	CHECK(last.what == (SchedulerAccountingChange::Mode | SchedulerAccountingChange::Semesters | SchedulerAccountingChange::Current | SchedulerAccountingChange::List), "%d", last.what);
	CHECK(accounting.isAvailable() && accounting.isEnabled());
	CHECK(accounting.semesters().size() == 3);
	CHECK(accounting.currentSemester() && accounting.currentSemester()->name == "2026B");
	CHECK(accounting.nextSemester() && accounting.nextSemester()->name == "2027A");
	CHECK(accounting.projectsIn("2027A") == 5, "%d", accounting.projectsIn("2027A"));
	const SchedulerProject *comets = accounting.project("2026b-031");
	CHECK(comets && comets->title == "Comets" && comets->used == 45900 && comets->left == -2700 && comets->tasks == 3 && comets->hours.value("2027A") == 54000);
	const SchedulerProject *outreach = accounting.project("OUTREACH");
	CHECK(outreach && !outreach->allocated && !outreach->hours.contains("2026B"));

	// the same values are no change
	agent.defineAll();
	settle(150);
	CHECK(changes == 1, "%d changes", changes);
	// one account that changes
	agent.projects["2026b-022"].used += 1;
	agent.defineTable();
	settle(150);
	CHECK(changes == 2 && last.what == 0 && last.projects == QSet<QString>({ "2026b-022" }), "%d %d", changes, last.what);

	// a request and its answer, whichever way its message comes
	for (bool message_first : { true, false }) {
		agent.message_first = message_first;
		QSignalSpy answers(&accounting, &SchedulerAccounting::answered);
		QString property = accounting.setHours("2026B-031", "2026B", message_first ? 50400 : 54000);
		CHECK_TEXT(property, "AGENT_SCHEDULER_PROJECT_2026B-031");
		CHECK_TEXT(agent.requests.last().texts.join(","), message_first ? "14" : "15");
		CHECK_TEXT(agent.requests.last().items.join(","), "2026B");
		CHECK(answers.size() == (message_first ? 1 : 2), "%d answers", answers.size());
		CHECK(answers.last()[1].toBool());
		CHECK_TEXT(answers.last()[2].toString(), "Project changed");
		// the views have the value with the answer
		CHECK(accounting.project("2026B-031")->hours["2026B"] == (message_first ? 50400 : 54000));
	}
	agent.message_first = true;
	{
		QSignalSpy answers(&accounting, &SchedulerAccounting::answered);
		accounting.setHours("2026B-031", "2026B", 0, true);
		CHECK(answers.size() == 1 && !answers[0][1].toBool() && answers[0][2].toString().contains("set 0 instead"));
		CHECK(accounting.project("2026B-031")->hours["2026B"] == 54000);
		// a change of another client is no answer
		agent.defineProject(agent.projects["2026b-031"]);
		CHECK(answers.size() == 1);
	}
	CHECK(accounting.setHours("NONE", "2026B", 3600).isEmpty());

	// a new semester deletes and defines all projects again: none of them goes away for the views
	changes = 0;
	const qint64 end = accounting.semesters().last().end;
	bool gone = false;
	auto watch = QObject::connect(&accounting, &SchedulerAccounting::changed, [&]() { gone |= accounting.projects().size() != 6; });
	accounting.addSemester("2027B", end + 1, 0, "2027A");
	settle(150);
	QObject::disconnect(watch);
	CHECK(!gone);
	CHECK(accounting.semesters().size() == 4 && accounting.semesters().last().end == 0);
	CHECK(accounting.projectsIn("2027B") == 5);
	CHECK_TEXT(agent.requests.last().texts[2], "");
	CHECK_TEXT(agent.requests.last().texts[1], SchedulerAccounting::isoTime(end + 1));

	// a dot in a name is '_' in the property
	accounting.addProject("X.1", "With a dot");
	settle(150);
	CHECK(accounting.project("x.1") && accounting.project("X.1")->property == "AGENT_SCHEDULER_PROJECT_X_1");
	accounting.setTitle("X.1", "Another");
	settle(150);
	CHECK(accounting.project("x.1") && accounting.project("x.1")->title == "Another");
	accounting.deleteProject("X.1");
	settle(150);
	CHECK(!accounting.project("x.1"));
	CHECK(last.what & SchedulerAccountingChange::List);

	accounting.adjust("2026B-031", "2026B", -5400, "Dome closed");
	CHECK_TEXT(agent.requests.last().texts.join(","), "2026B-031,2026B,-1.5,Dome closed");
	accounting.setEnabled(false);
	CHECK(!accounting.isEnabled());
	CHECK(agent.requests.last().type == SchedulerRequest::Switch && agent.requests.last().items.first() == "DISABLED");

	accounting.setAgent("Scheduler Agent @ other");
	CHECK(!accounting.isAvailable() && accounting.projects().isEmpty() && accounting.semesters().isEmpty() && !accounting.currentSemester());
}
