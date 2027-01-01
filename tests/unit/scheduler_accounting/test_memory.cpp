// The memory of the accounting at the limits of the agent, 256 projects and 64 semesters: what it takes, and that it
// does not grow while the agent updates it, the window and the dialogs open and close, and the agent comes and goes.
#include "check.h"
#include "fake_agent.h"
#include "SchedulerAccounting.h"
#include "SchedulerAccountingDialogs.h"
#include "SchedulerHoursWindow.h"
#include "SchedulerProjectField.h"
#include "SchedulerProjectModels.h"
#include "SchedulerProjectsPage.h"
#include "SchedulerTable.h"

#include <QAbstractItemView>
#include <QCompleter>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QPixmapCache>
#include <QTest>
#include <functional>
#include <malloc.h>

/* the heap in use, in KB */
static double heap() {
	settle();
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33))
	struct mallinfo2 info = mallinfo2();
#else
	struct mallinfo info = mallinfo();
#endif
	return (info.uordblks + info.hblkhd) / 1024.0;
}

/* repeats a step: after a warm up, which fills the caches of Qt, the heap may grow by at most limit KB a round. The least
   growth of three parts counts: a cache that fills late is no leak, a leak is in every part. */
static void repeat(const char *what, int rounds, double limit, std::function<void()> step) {
	QElapsedTimer timer;
	timer.start();
	for (int i = 0; i < rounds; i++) step();
	double least = 1e9;
	for (int part = 0; part < 3; part++) {
		double before = heap();
		for (int i = 0; i < rounds; i++) step();
		least = qMin(least, (heap() - before) / rounds);
	}
	fprintf(stderr, "%-46s %8.3f KB a round, %6.1f ms a round\n", what, least, timer.elapsed() / (4.0 * rounds));
	CHECK(least <= limit, "%s grows by %.3f KB a round", what, least);
}

void testMemory() {
	FakeAgent agent;
	agent.fillMany(256, 64);
	double start = heap();
	SchedulerAccounting *accounting = new SchedulerAccounting();
	agent.define = [&](const SchedulerProperty& property) { accounting->update(property); };
	agent.remove = [&](const QString& property) { accounting->remove(property); };
	agent.message = [&](const QString& property, const QString& text) { accounting->noteMessage(property, text); };
	QObject::connect(accounting, &SchedulerAccounting::sendRequests, &agent, &FakeAgent::onRequests);
	accounting->setAgent(agent.device);
	QElapsedTimer timer;
	timer.start();
	agent.defineAll();
	accounting->flush();
	double loaded = heap() - start;
	fprintf(stderr, "256 projects with hours in 64 semesters: %.0f KB, read in %lld ms\n", loaded, timer.elapsed());
	CHECK(accounting->projects().size() == 256 && accounting->semesters().size() == 64);
	CHECK(loaded < 4096, "%.0f KB", loaded);

	SchedulerProjectsPage *page = new SchedulerProjectsPage(accounting);
	page->resize(760, 700);
	page->show();
	settle();
	fprintf(stderr, "with the Projects tab: %.0f KB\n", heap() - start);

	int round = 0;
	repeat("an account changes", 200, 0.1, [&]() {
		agent.projects["p007"].used = 1 + ++round % 8;
		agent.defineTable();
		accounting->flush();
		settle();
	});
	repeat("the same properties again", 5, 1, [&]() {
		agent.defineAll();
		accounting->flush();
		settle();
	});
	repeat("hours are edited in the cell", 400, 0.1, [&]() {
		typeIn(page->table(), "p003", SchedulerAccountsModel::Hours, ++round % 2 ? "11" : "12");
		accounting->flush();
		agent.requests.clear();
	});
	repeat("a refused value", 50, 0.2, [&]() {
		typeIn(page->table(), "p003", SchedulerAccountsModel::Hours, "x");
		typeIn(page->table(), "p003", SchedulerAccountsModel::Hours, "12");
		accounting->flush();
		agent.requests.clear();
	});
	repeat("the filter", 50, 0.1, [&]() {
		page->table()->setFilter("P01");
		settle();
		page->table()->setFilter("");
		settle();
	});
	repeat("a project is added and deleted", 10, 1, [&]() {
		accounting->addProject("NEW", "x");
		accounting->flush();
		settle();
		accounting->deleteProject("NEW");
		accounting->flush();
		agent.requests.clear();
		settle();
	});
	{
		SchedulerProjectField field;
		field.setAccounting(accounting);
		field.show();
		repeat("the list of the project field", 20, 0.5, [&]() {
			field.showPopup();
			settle();
			QTest::keyClicks(field.lineEdit(), "P01");
			settle();
			field.lineEdit()->completer()->popup()->hide();
			field.lineEdit()->clear();
			settle();
		});
	}
	repeat("the project field is made and deleted", 20, 1, [&]() {
		SchedulerProjectField field;
		field.setAccounting(accounting);
		field.show();
		field.showPopup();
		settle();
	});
	repeat("an empty window", 10, 2, [&]() {
		QDialog *dialog = new QDialog(page, Qt::Window);
		dialog->setAttribute(Qt::WA_DeleteOnClose);
		dialog->resize(900, 500);
		dialog->show();
		settle();
		dialog->close();
		settle();
	});
	repeat("the window with the hours", 10, 2, [&]() {
		page->showHours();
		settle();
		page->findChild<SchedulerHoursWindow *>()->close();
		settle();
	});
	CHECK(page->findChildren<QDialog *>().isEmpty());
	page->showHours();
	SchedulerHoursWindow *window = page->findChild<SchedulerHoursWindow *>();
	repeat("a semester goes and comes, the window open", 2, 40, [&]() {
		const FakeAgent::Semester last = agent.semesters.last();
		accounting->deleteSemester(last.name);
		accounting->flush();
		settle();
		accounting->addSemester(last.name, last.start, last.end, "S00");
		accounting->flush();
		settle();
	});
	window->close();
	repeat("the dialogs", 20, 2, [&]() {
		for (QDialog *dialog : { static_cast<QDialog *>(new SchedulerProjectDialog(accounting, QString(), QString(), page)), static_cast<QDialog *>(new SchedulerAdjustDialog(accounting, "p001", page)),
			static_cast<QDialog *>(new SchedulerSemesterDialog(accounting, SchedulerSemesterDialog::Add, QString(), page)),
			static_cast<QDialog *>(new SchedulerSemesterDialog(accounting, SchedulerSemesterDialog::Edit, "S01", page)) }) {
			dialog->open();
			settle();
			dialog->reject();
			settle();
		}
	});
	CHECK(page->findChildren<QDialog *>().isEmpty());
	repeat("the agent goes and comes", 3, 20, [&]() {
		accounting->clear();
		settle();
		agent.defineAll();
		accounting->flush();
		settle();
	});

	delete page;
	delete accounting;
	// all of it again and again: nothing stays, what the first round leaves are the fonts and the caches of Qt
	repeat("the whole tab is made and deleted", 3, 20, [&]() {
		SchedulerAccounting again;
		agent.define = [&](const SchedulerProperty& property) { again.update(property); };
		again.setAgent(agent.device);
		agent.defineAll();
		again.flush();
		SchedulerProjectsPage tab(&again);
		tab.resize(760, 700);
		tab.show();
		settle();
		tab.showHours();
		settle();
	});
	QPixmapCache::clear();
	fprintf(stderr, "left after all of it: %.0f KB\n", heap() - start);
}
