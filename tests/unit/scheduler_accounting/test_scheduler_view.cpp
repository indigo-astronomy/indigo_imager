// The Scheduler view with an agent that has the accounting: the Projects tab, the deferred tasks, the events of the
// history, and the ways between the tabs. And an agent without it, which has to look as before.
#include "check.h"
#include "fake_agent.h"
#include "SchedulerAccounting.h"
#include "SchedulerHoursWindow.h"
#include "SchedulerAccountingDialogs.h"
#include "SchedulerProjectsPage.h"
#include "SchedulerTable.h"
#include "SchedulerTask.h"
#include "SchedulerTaskEditor.h"
#include "SchedulerWidget.h"

#include <QApplication>
#include <QDateTimeEdit>
#include <QLabel>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>

static const char *DEVICE = "Scheduler Agent";

/* the view connected to a fake agent, with its task list and history */
struct View {
	FakeAgent agent;
	SchedulerWidget widget;
	QTabWidget *tabs;
	QTreeWidget *tasks, *history;

	explicit View(bool accounting = true) {
		agent.define = [this](const SchedulerProperty& property) { widget.defineProperty(property); };
		agent.remove = [this](const QString& property) { widget.deleteProperty(DEVICE, property); };
		agent.message = [this](const QString& property, const QString& text) { widget.noteMessage(DEVICE, property, text); };
		QObject::connect(&widget, &SchedulerWidget::sendRequests, &agent, &FakeAgent::onRequests);
		tabs = child<QTabWidget>(&widget, "SchedulerTabs");
		tasks = child<QTreeWidget>(&widget, "SchedulerTasks");
		history = child<QTreeWidget>(&widget, "SchedulerHistory");
		widget.resize(760, 800);
		widget.show();
		SchedulerProperty state;
		state.device = DEVICE;
		state.name = "AGENT_SCHEDULER_STATE";
		widget.defineProperty(state);
		agent.fill();
		if (accounting) agent.defineAll();
		defineTasks(accounting);
		defineHistory(accounting);
		settle(250);
	}

	void defineTasks(bool accounting) {
		// ID | NAME | STATE | FLAGS | PRIORITY | RUNS | RETRIES | DURATION | NEXT | LAST | TARGET_TYPE | (PROJECT |) REASON
		const QString row = "%1 | %2 | %3 | %4 | normal 50 | 0/1 | 2 | 1h00 | - | - | radec | %5%6";
		auto line = [&](const QString& id, const QString& name, const QString& state, const QString& flags, const QString& project, const QString& reason) {
			return row.arg(id, name, state, flags, accounting ? project + " | " : QString(), reason);
		};
		QList<QPair<QString, QString>> items = { { "HEADER", QString("ID | NAME | STATE | FLAGS | PRIORITY | RUNS | RETRIES | DURATION | NEXT | LAST | TARGET_TYPE | %1REASON").arg(accounting ? "PROJECT | " : "") },
			{ "1", line("#1", "M31", "UNPLANNED", "unplanned", "2026B-017", "-") },
			{ "2", line("#2", "Halley", accounting ? "DEFERRED" : "UNPLANNED", accounting ? "hours exhausted" : "unplanned", "2026b-031", "project '2026b-031' hours exhausted in semester '2026B' (-0h45)") },
			{ "3", line("#3", "Encke", accounting ? "DEFERRED" : "DONE", accounting ? "hours exhausted, urgent" : "-", "2026B-031", "-") },
			{ "4", line("#4", "Stray", accounting ? "DEFERRED" : "UNPLANNED", accounting ? "unknown project" : "unplanned", "NOVAE", "project 'NOVAE' is not known") },
			{ "5", line("#5", "Flats", "DISABLED", "disabled", "-", "-") } };
		agent.define(FakeAgent::text(DEVICE, "AGENT_SCHEDULER_TASKS", "Tasks", SCHEDULER_OK, items));
	}

	void defineHistory(bool accounting) {
		// NIGHT | START | END | ID | NAME | KIND | PRIORITY | STATE | REPEAT | QUALITY | TARGET_TYPE | TARGET | (PROJECT | CHARGE |) REASON
		QStringList lines;
		auto add = [&](const QString& id, const QString& name, const QString& kind, const QString& state, const QString& project, const QString& charge, const QString& reason) {
			lines << QString("2026-12-30 | 2026-12-30T20:00:00Z | 2026-12-30T21:30:00Z | %1 | %2 | %3 | - | %4 | - | - | - | - | %5%6")
				.arg(id, name, kind, state, accounting ? project + " | " + charge + " | " : QString(), reason);
		};
		add("#1.1", "M31", "task", "SUCCEEDED", "2026B-017", "1h30", "-");
		add("#2.1", "Halley", "task", "FAILED", "2026b-031", "-", "guiding failed");
		if (accounting) {
			add("E1", "-", "semester", "ENDED", "-", "-", "semester '2027A' added");
			add("E2", "-", "allocation", "ENDED", "2026B-031", "-", "project '2026B-031' semester '2026B' hours 12h00 (new)");
			add("E3", "-", "adjust", "ENDED", "2026B-031", "-0h45", "project '2026B-031' semester '2026B' adjusted by -0h45: clouds");
			add("E4", "-", "balance", "ENDED", "OUTREACH", "-", "project 'OUTREACH' semester '2026A' ended");
		}
		add("E5", "-", "hold", "ENDED", "-", "-", "unsafe conditions");
		agent.define(FakeAgent::text(DEVICE, "AGENT_SCHEDULER_HISTORY", "History", SCHEDULER_OK, { { "HEADER",
			QString("NIGHT | START | END | ID | NAME | KIND | PRIORITY | STATE | REPEAT | QUALITY | TARGET_TYPE | TARGET | %1REASON").arg(accounting ? "PROJECT | CHARGE | " : "") }, { "ENTRIES", lines.join('\n') } }));
	}

	QStringList tabNames() const {
		QStringList names;
		for (int i = 0; i < tabs->count(); i++) names << tabs->tabText(i);
		return names;
	}

	/* the rows a list shows, a group by its title */
	static QString rows(QTreeWidget *list, int column) {
		QStringList names;
		for (int i = 0; i < list->topLevelItemCount(); i++) {
			QTreeWidgetItem *item = list->topLevelItem(i);
			if (item->isHidden()) continue;
			names << (item->data(0, Qt::UserRole + 5).toBool() ? "[" + item->text(0) + "]" : item->text(column));
		}
		return names.join(" ");
	}

	/* the actions of the context menu of a task, the one with the text picked is triggered */
	QStringList menu(const QString& task, const QString& pick = QString()) {
		QStringList names;
		for (int i = 0; i < tasks->topLevelItemCount(); i++) {
			if (tasks->topLevelItem(i)->text(1) != task) continue;
			QTimer::singleShot(0, [&names, pick]() {
				QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
				if (!menu) return;
				QAction *picked = nullptr;
				for (QAction *action : menu->actions()) {
					names << action->text();
					if (action->text() == pick) picked = action;
				}
				menu->close();
				if (picked) picked->trigger();
			});
			emit tasks->customContextMenuRequested(tasks->visualItemRect(tasks->topLevelItem(i)).center());
		}
		return names;
	}
};

/* the project of the task in the editor */
static void testEditorProject() {
	View view;
	SchedulerTaskEditor *editor = view.widget.findChild<SchedulerTaskEditor *>();
	QCheckBox *checked = child<QCheckBox>(editor, "TaskField_project");
	QComboBox *field = child<QComboBox>(editor, "TaskField_project_0");
	QLabel *warning = child<QLabel>(editor, "TaskField_project_warning");
	auto warned = [&]() { return warning->isHidden() ? QString() : warning->text(); };
	CHECK_TEXT(checked->text(), "Project ID");
	QTabWidget *pages = child<QTabWidget>(editor, "SchedulerEditorPages");
	const QString body = "// @project %1\n%2\nvar sequence = new Sequence(scheduler_task.name);\nsequence.wait(1);\nsequence.start();\n";
	auto load = [&](const QString& project, const QString& more = QString()) {
		editor->loadTask("// @task A\n" + body.arg(project, more), "A");
		settle();
	};
	CHECK_TEXT(pages->tabText(0) + "," + pages->tabText(1) + "," + pages->tabText(2) + "," + pages->tabText(3), "Scheduling,Steps,Data,Text");
	CHECK(pages->widget(0)->isAncestorOf(field) && pages->widget(2)->isAncestorOf(child<QCheckBox>(editor, "TaskField_folder")));
	CHECK_TEXT(child<QCheckBox>(editor, "TaskField_pi")->text(), "Principal investigator");
	load("2026b-017");
	CHECK(checked->isChecked());
	CHECK_TEXT(warned(), "");
	CHECK_TEXT(field->currentText(), "2026b-017");
	CHECK(!editor->isModified());
	load("NOVAE");
	CHECK_TEXT(warned(), "Unknown project");
	CHECK(!editor->isModified());
	checked->click();
	CHECK(!editor->taskText().contains("@project"));
	CHECK_TEXT(warned(), "Project ID is required");
	checked->click();
	CHECK_TEXT(warned(), "Unknown project");
	CHECK(editor->taskText().contains("// @project NOVAE\n"));
	field->lineEdit()->setText("2026B-031");
	CHECK_TEXT(warned(), "");
	CHECK(editor->isModified());
	CHECK(editor->taskText().contains("// @project 2026B-031\n"));
	field->lineEdit()->clear();
	CHECK_TEXT(warned(), "Project ID is required");
	editor->newTask();
	CHECK_TEXT(warned(), "Project ID is required");
	// a hook runs without a project
	load("NOVAE", "// @priority hook\n");
	CHECK_TEXT(warned(), "");
	checked->click();
	CHECK_TEXT(warned(), "");
	load("NOVAE");
	view.widget.accounting()->setEnabled(false);
	view.widget.accounting()->flush();
	CHECK_TEXT(warned(), "");
	CHECK(!editor->isModified());
	checked->click();
	CHECK_TEXT(warned(), "");
}

void testSchedulerView() {
	testEditorProject();
	CHECK(scheduler_project_matches("@2026b", false, "2026B-017"));
	CHECK(!scheduler_project_matches("@2026b", true, "2026B-017"));
	CHECK(scheduler_project_matches("@2026b-017", true, "2026B-017"));
	CHECK(scheduler_project_matches("@", false, "P1") && !scheduler_project_matches("@", false, ""));

	{
		View view;
		SchedulerProjectsPage *page = view.widget.findChild<SchedulerProjectsPage *>();
		CHECK_TEXT(view.tabNames().join(","), "Tasks,Night plan,Projects,History,Hooks,Settings");
		CHECK(page && page->isEnabled());
		CHECK_TEXT(View::rows(view.tasks, 1), "[Unplanned (1)] M31 [Deferred by accounting (3)] Halley Encke Stray [Held back (1)] Flats");
		CHECK(view.widget.accounting()->exhaustedTasks("2026B-031") == 2);

		// the current semester over the chart
		QLabel *semester = child<QLabel>(view.widget.controlPanel(), "SchedulerCurrentSemester");
		CHECK(semester->text().startsWith("Semester 2026B, ") && semester->text().endsWith(" left"), "%s", semester->text().toUtf8().constData());
		CHECK(semester->toolTip().contains("2026B, from "));
		const QList<FakeAgent::Semester> semesters = view.agent.semesters;
		const qint64 now = QDateTime::currentSecsSinceEpoch();
		auto only = [&](const QList<FakeAgent::Semester>& list) {
			for (const FakeAgent::Semester& old : view.agent.semesters) view.agent.remove("AGENT_SCHEDULER_SEMESTER_" + old.name);
			view.agent.semesters = list;
			for (const FakeAgent::Semester& added : list) view.agent.defineSemester(added);
			view.agent.defineCurrent();
			settle(250);
		};
		only({ { "A-very-long-name-of-a-semester", now - 1000, 0 } });
		CHECK_TEXT(semester->text(), QString::fromUtf8("Semester A-very-long-nam\u2026"));
		CHECK(semester->toolTip().contains("A-very-long-name-of-a-semester, from ") && semester->toolTip().contains("with no end"));
		only({});
		CHECK(semester->text().contains("led-red") && semester->text().endsWith(" No current semester"), "%s", semester->text().toUtf8().constData());
		only(semesters);
		CHECK(semester->text().startsWith("Semester 2026B, "));

		// the order by project
		QComboBox *order = child<QComboBox>(&view.widget, "SchedulerTasksOrder");
		CHECK(order->findText("Project") >= 0);
		view.widget.setTasksOrder(SchedulerWidget::ORDER_BY_PROJECT);
		CHECK_TEXT(View::rows(view.tasks, 1), "[2026B-017 (1)] M31 [2026B-031 (2)] Halley Encke [NOVAE (1)] Stray [No project (1)] Flats");
		CHECK_TEXT(order->currentText(), "Project");
		view.widget.setTasksOrder(SchedulerWidget::ORDER_BY_STATE);

		// the tasks of a project
		QLineEdit *filter = child<QLineEdit>(&view.widget, "SchedulerTasksFilter");
		filter->setText("@2026B-0");
		CHECK_TEXT(View::rows(view.tasks, 1), "[Unplanned (1 of 1)] M31 [Deferred by accounting (2 of 3)] Halley Encke");
		view.tabs->setCurrentWidget(page);
		page->selectProject("2026B-031");
		child<QPushButton>(page, "SchedulerShowTasks")->click();
		CHECK(view.tabs->currentIndex() == 0);
		CHECK_TEXT(filter->text(), "@2026B-031");
		CHECK_TEXT(View::rows(view.tasks, 1), "[Deferred by accounting (2 of 3)] Halley Encke");
		filter->clear();

		// the events of the history and its projects
		QLineEdit *history_filter = child<QLineEdit>(&view.widget, "SchedulerHistoryFilter");
		CHECK_TEXT(history_filter->placeholderText(), "Filter by name, #ID or @project");
		CHECK_TEXT(filter->placeholderText(), "Filter by name, #ID or @project");
		for (const char *title : { "semester", "hours", "adjustment", "balance", "hold" }) {
			history_filter->setText(title);
			CHECK(View::rows(view.history, 3).count('E') == 1, "%s: %s", title, View::rows(view.history, 3).toUtf8().constData());
		}
		history_filter->setText("x");
		view.tabs->setCurrentWidget(page);
		child<QPushButton>(page, "SchedulerShowHistory")->click();
		CHECK_TEXT(view.tabs->tabText(view.tabs->currentIndex()), "History");
		CHECK_TEXT(history_filter->text(), "@2026B-031");
		CHECK_TEXT(View::rows(view.history, 3), "#2.1 E2 E3");
		// the filter stays with new rows
		view.defineHistory(true);
		CHECK_TEXT(View::rows(view.history, 3), "#2.1 E2 E3");
		// the start of the projects, as it is typed; the whole ID of one is this project alone
		history_filter->setText("@2026b-0");
		CHECK_TEXT(View::rows(view.history, 3), "#1.1 #2.1 E2 E3");
		history_filter->setText("@nothing");
		CHECK_TEXT(View::rows(view.history, 3), "");
		history_filter->clear();
		CHECK(View::rows(view.history, 3).split(' ').size() == 7);

		// the context menu of the tasks
		view.tabs->setCurrentIndex(0);
		CHECK(view.menu("M31").contains("Show project 2026B-017") && !view.menu("M31").join(",").contains("Give hours"));
		CHECK(!view.menu("Flats").join(",").contains("project"));
		view.menu("Halley", "Give hours to 2026b-031...");
		CHECK(view.tabs->currentWidget() == page && page->table()->selectedKey() == "2026b-031");
		CHECK(page->table()->findChild<QLineEdit *>("SchedulerTableEditor"));
		view.tabs->setCurrentIndex(0);
		view.menu("Stray", "Add project NOVAE...");
		SchedulerProjectDialog *dialog = view.widget.findChild<SchedulerProjectDialog *>();
		CHECK(dialog && dialog->isVisible() && child<QLineEdit>(dialog, "SchedulerProjectId")->text() == "NOVAE");
		delete dialog;

		// off: the projects are still there, the tasks have none
		view.agent.enabled = false;
		view.agent.defineAccounting();
		view.defineTasks(false);
		view.defineHistory(false);
		settle(300);
		CHECK_TEXT(semester->text(), "");
		CHECK_TEXT(semester->toolTip(), "");
		CHECK(view.tabNames().contains("Projects") && history_filter->placeholderText() == "Filter by name or #ID" && order->findText("Project") < 0);

		// the connection is lost with the tab open: it stays, disabled, and the window closes
		view.tabs->setCurrentWidget(page);
		page->showHours();
		view.widget.deleteProperty(DEVICE, QString());
		settle(150);
		CHECK(view.tabs->currentWidget() == page && !page->isEnabled());
		CHECK(!view.widget.findChild<SchedulerHoursWindow *>());
	}
	{
		// an agent without the accounting
		View view(false);
		CHECK_TEXT(view.tabNames().join(","), "Tasks,Night plan,History,Hooks,Settings");
		CHECK_TEXT(View::rows(view.tasks, 1), "[Unplanned (3)] M31 Halley Stray [Held back (1)] Flats [Finished (1)] Encke");
		CHECK(child<QComboBox>(&view.widget, "SchedulerTasksOrder")->findText("Project") < 0);
		CHECK_TEXT(child<QLineEdit>(&view.widget, "SchedulerHistoryFilter")->placeholderText(), "Filter by name or #ID");
		CHECK(!view.menu("M31").join(",").contains("project"));
		// a saved order by project is kept for an agent that has it, and is the one by state here
		view.widget.setTasksOrder(SchedulerWidget::ORDER_BY_PROJECT);
		CHECK(view.widget.tasksOrder() == SchedulerWidget::ORDER_BY_PROJECT);
		CHECK_TEXT(child<QComboBox>(&view.widget, "SchedulerTasksOrder")->currentText(), "State");
		CHECK(View::rows(view.tasks, 1).startsWith("[Unplanned (3)]"));
	}
}

void makeShots(const QString& dir) {
	// the font and the size of the pictures of the users guide
	QApplication::setFont(QFont("DejaVu Sans", 10));
	View view;
	view.widget.resize(790, 560);
	SchedulerProjectsPage *page = view.widget.findChild<SchedulerProjectsPage *>();
	auto shot = [&](QWidget *widget, const char *name) {
		settle(200);
		widget->grab().save(QDir(dir).filePath(QString(name) + ".png"));
	};
	shot(&view.widget, "tasks");
	view.widget.controlPanel()->resize(400, 640);
	shot(view.widget.controlPanel(), "control_panel");
	view.tabs->setCurrentIndex(3);
	shot(&view.widget, "history");
	view.tabs->setCurrentWidget(page);
	page->selectProject("2026B-031");
	shot(&view.widget, "projects");
	page->showHours();
	SchedulerHoursWindow *window = view.widget.findChild<SchedulerHoursWindow *>();
	window->activateWindow();
	window->table()->setFocus();
	window->table()->setCurrentIndex(window->table()->model()->index(2, 4));
	shot(window, "hours");
	typeIn(window->table(), "2026b-022", 4, "lots");
	shot(window, "hours_refused");
	auto dialog = [&](SchedulerRequestDialog *made, const char *name) {
		made->open();
		shot(made, name);
		delete made;
	};
	SchedulerAccounting *accounting = view.widget.accounting();
	SchedulerAdjustDialog *adjust = new SchedulerAdjustDialog(accounting, "2026b-031", nullptr);
	adjust->findChild<QLineEdit *>("SchedulerAdjustTime")->setText("1h30");
	adjust->findChild<QLineEdit *>("SchedulerAdjustReason")->setText("Dome half closed on 28 December");
	dialog(adjust, "adjust");
	SchedulerAdjustDialog *charge = new SchedulerAdjustDialog(accounting, "2026b-017", nullptr);
	charge->findChild<QComboBox *>("SchedulerAdjustAction")->setCurrentText("Charge");
	charge->findChild<QLineEdit *>("SchedulerAdjustTime")->setText("90");
	dialog(charge, "adjust_charge");
	SchedulerAdjustDialog *excess = new SchedulerAdjustDialog(accounting, "2026b-031", nullptr);
	excess->findChild<QLineEdit *>("SchedulerAdjustTime")->setText("20h");
	excess->findChild<QLineEdit *>("SchedulerAdjustReason")->setText("Dome half closed on 28 December");
	dialog(excess, "adjust_too_much");
	SchedulerAdjustDialog *other = new SchedulerAdjustDialog(accounting, "2026b-031", nullptr);
	other->findChild<QComboBox *>("SchedulerAdjustSemester")->setCurrentIndex(0);
	dialog(other, "adjust_other_semester");
	dialog(new SchedulerSemesterDialog(accounting, SchedulerSemesterDialog::Add, QString(), nullptr), "new_semester");
	dialog(new SchedulerSemesterDialog(accounting, SchedulerSemesterDialog::Edit, "2026B", nullptr), "edit_semester");
	dialog(new SchedulerProjectDialog(accounting, QString(), QString(), nullptr), "new_project");
	dialog(new SchedulerProjectDialog(accounting, "2026b-031", QString(), nullptr), "edit_project");
	// refused with a long reason
	SchedulerSemesterDialog *refused = new SchedulerSemesterDialog(accounting, SchedulerSemesterDialog::Add, QString(), nullptr);
	refused->open();
	refused->findChild<QDateTimeEdit *>("SchedulerSemesterStart")->setDateTime(QDateTime::currentDateTimeUtc());
	refused->findChild<QPushButton *>("SchedulerDialogAccept")->click();
	settle();
	QLabel *reason = refused->findChild<QLabel *>("SchedulerDialogError");
	reason->setText(reason->text() + ", 2026-08-01T00:00:00Z to 2027-01-31T23:59:59Z, the semesters may not overlap and only the last one can be open");
	dialog(refused, "refused");
}
