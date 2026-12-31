#include "fake_agent.h"
#include "SchedulerHours.h"

#include <QDateTime>

SchedulerProperty FakeAgent::text(const QString& device, const QString& name, const QString& label, int state, const QList<QPair<QString, QString>>& items) {
	SchedulerProperty property;
	property.device = device;
	property.name = name;
	property.label = label;
	property.state = state;
	for (const auto& entry : items) {
		SchedulerItem item;
		item.name = entry.first;
		item.text = entry.second;
		property.items.append(item);
	}
	return property;
}

static QString iso(qint64 time) {
	return time ? QDateTime::fromSecsSinceEpoch(time, Qt::UTC).toString("yyyy-MM-ddTHH:mm:ssZ") : QString();
}

void FakeAgent::fill() {
	const qint64 now = QDateTime::currentSecsSinceEpoch(), day = 86400;
	enabled = true;
	semesters = { { "2026A", now - 300 * day, now - 150 * day - 1 }, { "2026B", now - 150 * day, now + 31 * day - 1 }, { "2027A", now + 31 * day, now + 212 * day } };
	auto add = [this](const QString& id, const QString& title, const QString& a, const QString& b, const QString& c, double used, double planned, int tasks) {
		Project project;
		project.id = id;
		project.title = title;
		if (!a.isEmpty()) project.hours["2026A"] = a;
		if (!b.isEmpty()) project.hours["2026B"] = b;
		if (!c.isEmpty()) project.hours["2027A"] = c;
		project.used = used;
		project.planned = planned;
		project.tasks = tasks;
		projects[id.toLower()] = project;
	};
	add("2026B-017", "Nearby galaxies", "", "40", "40", 31 + 25 / 60.0, 1 + 41 / 60.0, 4);
	add("2026B-022", "Open clusters", "20", "30", "", 18 + 40 / 60.0, 1.25, 6);
	add("2026B-031", "Comets", "10", "12", "15", 12.75, 0, 3);
	add("2026B-040", "Variable stars", "25", "25", "25", 23 + 20 / 60.0, 1 + 26 / 60.0, 5);
	add("2026B-044", "Asteroid light curves", "", "15", "20", 4 + 5 / 60.0, 29 / 60.0, 3);
	add("OUTREACH", "Public nights", "6", "", "8", 0, 0, 2);
}

void FakeAgent::fillMany(int project_count, int semester_count) {
	const qint64 now = QDateTime::currentSecsSinceEpoch(), length = 180 * 86400LL;
	enabled = true;
	for (int i = 0; i < semester_count; i++) {
		// the last but one is current
		qint64 start = now - length / 2 + (i - semester_count + 2) * length;
		semesters.append({ QString("S%1").arg(i, 2, 10, QChar('0')), start, start + length - 1 });
	}
	for (int i = 0; i < project_count; i++) {
		Project project;
		project.id = QString("P%1").arg(i, 3, 10, QChar('0'));
		project.title = QString("Project number %1").arg(i);
		for (const Semester& semester : semesters) project.hours[semester.name] = QString::number(10 + i % 30);
		project.used = i % 12;
		project.tasks = i % 5;
		projects[project.id.toLower()] = project;
	}
}

const FakeAgent::Semester *FakeAgent::current() const {
	const qint64 now = QDateTime::currentSecsSinceEpoch();
	for (const Semester& semester : semesters) {
		if (semester.start <= now && (semester.end == 0 || semester.end >= now)) return &semester;
	}
	return nullptr;
}

void FakeAgent::defineAccounting(int state) {
	SchedulerProperty property = text(device, "AGENT_SCHEDULER_ACCOUNTING", "Project time accounting", state, { { "ENABLED", "" }, { "DISABLED", "" } });
	property.items[0].on = enabled;
	property.items[1].on = !enabled;
	define(property);
}

void FakeAgent::defineCurrent() {
	const qint64 now = QDateTime::currentSecsSinceEpoch();
	const Semester *semester = current();
	QString next, left = "no current semester";
	for (int i = semesters.size() - 1; i >= 0; i--) if (semesters[i].start > now) next = semesters[i].name;
	if (semester) left = semester->end ? QString("%1d %2h").arg((semester->end - now) / 86400).arg((semester->end - now) / 3600 % 24, 2, 10, QChar('0')) : QString("open");
	define(text(device, "AGENT_SCHEDULER_CURRENT_SEMESTER", "Current semester", !enabled ? SCHEDULER_IDLE : semester ? SCHEDULER_OK : SCHEDULER_ALERT,
		{ { "NAME", semester ? semester->name : "" }, { "START", semester ? iso(semester->start) : "" }, { "END", semester ? iso(semester->end) : "" }, { "LEFT", left }, { "NEXT", next } }));
}

void FakeAgent::defineSemester(const Semester& semester, int state) {
	define(text(device, semesterProperty(semester.name), "Semester " + semester.name, state, { { "START", iso(semester.start) }, { "END", iso(semester.end) } }));
}

void FakeAgent::defineProject(const Project& project, int state) {
	QList<QPair<QString, QString>> items = { { "TITLE", project.title } };
	for (const Semester& semester : semesters) items.append({ semester.name, project.hours.value(semester.name) });
	define(text(device, projectProperty(project.id), project.title.isEmpty() ? project.id : project.id + " " + project.title, state, items));
}

void FakeAgent::defineTable() {
	QList<QPair<QString, QString>> items = { { "HEADER", "PROJECT | TITLE | HOURS | RUNS | ADJUSTED | USED | PLANNED | REMAINING | TASKS | STATE" } };
	const Semester *semester = current();
	for (const Project& project : projects) {
		QString title = project.title.isEmpty() ? QString("-") : project.title, row;
		if (semester && project.hours.contains(semester->name)) {
			auto time = [](double hours) { return SchedulerHours::text(qRound64(hours * 3600)); };
			double hours = project.hours[semester->name].toDouble();
			row = QString("%1 | %2 | %3 | %4 | +0h00 | %4 | %5 | %6 | %7 | %8").arg(project.id, title, time(hours), time(project.used), time(project.planned), time(hours - project.used))
				.arg(project.tasks).arg(hours > project.used ? "active" : "exhausted");
		} else {
			row = QString("%1 | %2 | - | - | - | - | - | - | %3 | no allocation").arg(project.id, title).arg(project.tasks);
		}
		items.append({ QString::number(items.size()), row });
	}
	define(text(device, "AGENT_SCHEDULER_PROJECTS", "Projects", SCHEDULER_OK, items));
}

void FakeAgent::defineAll() {
	defineAccounting();
	defineCurrent();
	defineTable();
	for (const Semester& semester : semesters) defineSemester(semester);
	for (const Project& project : projects) defineProject(project);
}

void FakeAgent::redefineProjects() {
	for (const Project& project : projects) {
		remove(projectProperty(project.id));
		defineProject(project);
	}
}

void FakeAgent::onRequests(const QList<SchedulerRequest>& list) {
	requests += list;
	if (silent) return;
	for (const SchedulerRequest& request : list) handle(request);
}

void FakeAgent::answer(const QString& property, bool ok, const QString& reply, std::function<void()> send) {
	if (!reply.isEmpty() && message_first) message(property, reply);
	if (send) send();
	else define(text(device, property, property, ok ? SCHEDULER_OK : SCHEDULER_ALERT, {}));
	if (!reply.isEmpty() && !message_first) message(property, reply);
}

void FakeAgent::handle(const SchedulerRequest& request) {
	auto value = [&request](const char *item) { return request.texts.value(request.items.indexOf(item)); };
	auto time = [&value](const char *item) { return value(item).isEmpty() ? 0 : QDateTime::fromString(value(item), Qt::ISODate).toSecsSinceEpoch(); };
	const QString& name = request.property;
	if (name == "AGENT_SCHEDULER_ACCOUNTING") {
		enabled = request.items.value(0) == "ENABLED";
		answer(name, true, enabled ? "Accounting enabled" : "Accounting disabled", [this]() { defineAccounting(); });
		defineCurrent();
	} else if (name == "AGENT_SCHEDULER_ADD_SEMESTER") {
		Semester semester = { value("NAME"), time("START"), time("END") };
		for (const Semester& other : semesters) {
			if (other.end != 0 && semester.start <= other.end && (semester.end == 0 || semester.end >= other.start)) {
				answer(name, false, QString("Semester '%1' rejected: it overlaps '%2'").arg(semester.name, other.name));
				return;
			}
		}
		if (!semesters.isEmpty() && semesters.last().end == 0 && semesters.last().start < semester.start) {
			semesters.last().end = semester.start - 1;
			defineSemester(semesters.last());
		}
		int at = 0;
		while (at < semesters.size() && semesters[at].start < semester.start) at++;
		semesters.insert(at, semester);
		for (Project& project : projects) {
			if (project.hours.contains(value("COPY_FROM"))) project.hours[semester.name] = project.hours[value("COPY_FROM")];
		}
		defineSemester(semester);
		redefineProjects();
		answer(name, true, QString("Semester '%1' added").arg(semester.name));
		defineCurrent();
		defineTable();
	} else if (name == "AGENT_SCHEDULER_DELETE_SEMESTER") {
		for (int i = 0; i < semesters.size(); i++) {
			if (semesters[i].name != value("NAME")) continue;
			remove(semesterProperty(semesters[i].name));
			for (Project& project : projects) project.hours.remove(semesters[i].name);
			semesters.removeAt(i);
			redefineProjects();
			answer(name, true, "Semester deleted");
			defineCurrent();
			defineTable();
			return;
		}
		answer(name, false, "Semester not found");
	} else if (name == "AGENT_SCHEDULER_ADD_PROJECT") {
		if (projects.contains(value("PROJECT").toLower())) {
			answer(name, false, QString("Project '%1' rejected: it exists").arg(value("PROJECT")));
			return;
		}
		Project project;
		project.id = value("PROJECT");
		project.title = value("TITLE");
		projects[project.id.toLower()] = project;
		defineProject(project);
		answer(name, true, QString("Project '%1' added").arg(project.id));
		defineTable();
	} else if (name == "AGENT_SCHEDULER_DELETE_PROJECT") {
		Project project = projects.take(value("PROJECT").toLower());
		remove(projectProperty(project.id));
		answer(name, true, QString("Project '%1' deleted").arg(project.id));
		defineTable();
	} else if (name == "AGENT_SCHEDULER_ADJUST") {
		Project& project = projects[value("PROJECT").toLower()];
		if (project.used + value("HOURS").toDouble() < 0) {
			answer(name, false, "Adjustment rejected: it would make USED negative");
			return;
		}
		project.used += value("HOURS").toDouble();
		answer(name, true, "adjusted");
		defineTable();
	} else if (name.startsWith("AGENT_SCHEDULER_PROJECT_")) {
		for (Project& project : projects) {
			if (projectProperty(project.id) != name) continue;
			for (int i = 0; i < request.items.size(); i++) {
				const QString& item = request.items[i];
				if (item == "TITLE") {
					project.title = request.texts[i];
					remove(name);
					defineProject(project);
				} else if (request.texts[i].isEmpty() && current() && item == current()->name && project.used > 0) {
					answer(name, false, QString("Project '%1' rejected: it used %2 in semester '%3', set 0 instead").arg(project.id, SchedulerHours::text(qRound64(project.used * 3600)), item),
						[this, &project]() { defineProject(project, SCHEDULER_ALERT); });
					return;
				} else if (request.texts[i].isEmpty()) {
					project.hours.remove(item);
				} else {
					project.hours[item] = request.texts[i];
				}
			}
			answer(name, true, "Project changed", [this, &project]() { defineProject(project); });
			defineTable();
			return;
		}
	} else if (name.startsWith("AGENT_SCHEDULER_SEMESTER_")) {
		for (Semester& semester : semesters) {
			if (semesterProperty(semester.name) != name) continue;
			semester.start = time("START");
			semester.end = time("END");
			answer(name, true, "Semester changed", [this, &semester]() { defineSemester(semester); });
			defineCurrent();
			defineTable();
			return;
		}
	}
}
