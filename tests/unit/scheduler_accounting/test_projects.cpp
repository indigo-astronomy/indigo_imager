// The widgets of the projects with a fake agent that answers them: the models of the tables, the dialogs, the buttons,
// the Projects tab and the window with the semesters.
#include "check.h"
#include "fake_agent.h"
#include "SchedulerAccounting.h"
#include "SchedulerAccountingDialogs.h"
#include "SchedulerHoursWindow.h"
#include "SchedulerProjectButtons.h"
#include "SchedulerProjectModels.h"
#include "SchedulerProjectsPage.h"
#include "SchedulerTable.h"
#include "SchedulerUsageBar.h"
#include "SchedulerValueTile.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>
#include <QToolButton>

typedef SchedulerAccountsModel Accounts;

/* an accounting connected to a fake agent */
struct Setup {
	FakeAgent agent;
	SchedulerAccounting accounting;

	explicit Setup(bool filled = true) {
		agent.define = [this](const SchedulerProperty& property) { accounting.update(property); };
		agent.remove = [this](const QString& property) { accounting.remove(property); };
		agent.message = [this](const QString& property, const QString& text) { accounting.noteMessage(property, text); };
		QObject::connect(&accounting, &SchedulerAccounting::sendRequests, &agent, &FakeAgent::onRequests);
		accounting.setAgent("Scheduler Agent");
		if (filled) agent.fill();
		agent.defineAll();
		accounting.flush();
	}
	QString lastRequest() const {
		if (agent.requests.isEmpty()) return QString();
		const SchedulerRequest& request = agent.requests.last();
		return request.property + " " + request.items.join(",") + " " + request.texts.join(",");
	}
};

static int editState(SchedulerTable *table, const QString& key, int column) {
	return table->tableModel()->index(table->tableModel()->rowOf(key), column).data(SchedulerTableModel::EditStateRole).toInt();
}

void testAccountsModel() {
	Setup s;
	Accounts *model = new Accounts(&s.accounting);
	SchedulerTable table(model);
	model->setParent(&table);
	table.resize(700, 400);
	table.show();
	QStringList row;
	for (int i = 0; i < Accounts::ColumnCount; i++) row << cell(&table, "2026b-031", i);
	CHECK_TEXT(row.join("|"), "2026B-031|Comets|12h00|12h45|0h00|-0h45|3|");
	row.clear();
	for (int i = 0; i < Accounts::ColumnCount; i++) row << cell(&table, "outreach", i);
	CHECK_TEXT(row.join("|"), QString::fromUtf8("OUTREACH|Public nights|\u2013|\u2013|\u2013|\u2013|2|no hours"));
	row.clear();
	for (int i = 0; i < Accounts::ColumnCount; i++) row << cell(&table, "", i);
	CHECK_TEXT(row.join("|"), "Total||122h00|90h15|4h51|31h45|23|");
	CHECK(model->index(2, Accounts::Use).data(SchedulerTableModel::UsageRole).value<SchedulerUsage>().isExhausted());
	CHECK(!model->index(0, Accounts::Use).data(SchedulerTableModel::UsageRole).value<SchedulerUsage>().isExhausted());

	// by the time left, a project without hours before the ones with the least
	table.sortByColumn(Accounts::Left, Qt::AscendingOrder);
	CHECK_TEXT(table.shownKeys().join(" "), "outreach 2026b-031 2026b-040 2026b-017 2026b-044 2026b-022");
	table.sortByColumn(Accounts::Id, Qt::AscendingOrder);

	// the total follows the filter, which looks in the ID and the title
	table.setFilter("COMET");
	CHECK_TEXT(table.shownKeys().join(" "), "2026b-031");
	CHECK_TEXT(cell(&table, "", Accounts::Id), "Total of 1 of 6");
	CHECK_TEXT(cell(&table, "", Accounts::Hours), "12h00");
	table.setFilter("2026b-04");
	CHECK_TEXT(cell(&table, "", Accounts::Used), "27h25");
	table.setFilter("");
	CHECK_TEXT(cell(&table, "", Accounts::Hours), "122h00");

	// only the rows that change are drawn again
	QSignalSpy resets(model, &QAbstractItemModel::modelReset), data(model, &QAbstractItemModel::dataChanged);
	s.agent.projects["2026b-022"].used += 1;
	s.agent.defineTable();
	s.accounting.flush();
	CHECK(resets.isEmpty() && data.size() == 2, "%d resets, %d changes", resets.size(), data.size());
	CHECK_TEXT(cell(&table, "2026b-022", Accounts::Used), "19h40");
	CHECK_TEXT(cell(&table, "", Accounts::Used), "91h15");

	// the hours edited in the cell
	CHECK(typeIn(&table, "2026b-031", Accounts::Hours, "14h30"));
	CHECK_TEXT(s.lastRequest(), "AGENT_SCHEDULER_PROJECT_2026B-031 2026B 14.5");
	s.accounting.flush();
	CHECK_TEXT(cell(&table, "2026b-031", Accounts::Hours), "14h30");
	CHECK_TEXT(cell(&table, "2026b-031", Accounts::Left), "1h45");
	CHECK(editState(&table, "2026b-031", Accounts::Hours) == SchedulerTableModel::Settled);
	// the same time sends nothing
	int requests = s.agent.requests.size();
	CHECK(typeIn(&table, "2026b-031", Accounts::Hours, "14.5"));
	CHECK(s.agent.requests.size() == requests);
	// not a time: it is not sent and stays in the cell with the reason
	QSignalSpy refused(model, &SchedulerTableModel::refused);
	CHECK(typeIn(&table, "2026b-031", Accounts::Hours, "lots"));
	CHECK(s.agent.requests.size() == requests);
	CHECK_TEXT(cell(&table, "2026b-031", Accounts::Hours), "lots");
	CHECK(editState(&table, "2026b-031", Accounts::Hours) == SchedulerTableModel::Refused);
	CHECK(refused.size() == 1 && refused[0][1].toString().contains("'lots' is not a time"));
	// a good one settles it
	CHECK(typeIn(&table, "2026b-031", Accounts::Hours, "16"));
	s.accounting.flush();
	CHECK_TEXT(cell(&table, "2026b-031", Accounts::Hours), "16h00");
	// refused by the agent, with its message before or after
	for (bool message_first : { true, false }) {
		s.agent.message_first = message_first;
		CHECK(typeIn(&table, "2026b-031", Accounts::Hours, ""));
		CHECK_TEXT(s.lastRequest(), "AGENT_SCHEDULER_PROJECT_2026B-031 2026B ");
		CHECK(editState(&table, "2026b-031", Accounts::Hours) == SchedulerTableModel::Refused);
		CHECK_TEXT(cell(&table, "2026b-031", Accounts::Hours), QString(QChar(0x2013)));
		CHECK(refused.last()[1].toString().contains("set 0 instead"), "%s", refused.last()[1].toString().toUtf8().constData());
		CHECK(table.tableModel()->index(2, Accounts::Hours).data(Qt::ToolTipRole).toString().contains("set 0 instead"));
	}
	s.agent.message_first = true;
	// on its way
	s.agent.silent = true;
	CHECK(typeIn(&table, "2026b-031", Accounts::Hours, "20"));
	CHECK(editState(&table, "2026b-031", Accounts::Hours) == SchedulerTableModel::Sent);
	CHECK_TEXT(cell(&table, "2026b-031", Accounts::Hours), "20h00");
	s.agent.silent = false;

	// no hours: they can be given
	CHECK(typeIn(&table, "outreach", Accounts::Hours, "5"));
	s.accounting.flush();
	CHECK_TEXT(cell(&table, "outreach", Accounts::Left), "5h00");
	CHECK(typeIn(&table, "outreach", Accounts::Hours, ""));
	s.accounting.flush();
	CHECK_TEXT(cell(&table, "outreach", Accounts::Use), "no hours");

	// a new project and a deleted one do not build the table again
	resets.clear();
	table.selectKey("2026b-040");
	s.accounting.addProject("2026B-000", "First");
	s.accounting.flush();
	settle();
	CHECK_TEXT(table.shownKeys().first(), "2026b-000");
	CHECK_TEXT(table.selectedKey(), "2026b-040");
	s.accounting.deleteProject("2026B-000");
	s.accounting.flush();
	settle();
	CHECK(table.shownKeys().size() == 6 && table.selectedKey() == "2026b-040" && resets.isEmpty());

	// without a current semester there are no hours to edit
	s.agent.semesters.removeAt(1);
	s.agent.defineCurrent();
	s.agent.defineTable();
	s.accounting.flush();
	CHECK(!table.editField("2026b-017", Accounts::Hours));
	// the last project goes with its total
	for (const QString& key : s.agent.projects.keys()) s.accounting.deleteProject(key);
	s.accounting.flush();
	settle();
	CHECK(model->rowCount() == 0 && model->totalRow() == -1, "%d", model->rowCount());
	s.accounting.addProject("ONE", "");
	s.accounting.flush();
	CHECK(model->rowCount() == 2);
}

void testHoursModel() {
	const qint64 now = QDateTime(QDate(2026, 12, 31), QTime(12, 0), Qt::UTC).toSecsSinceEpoch();
	CHECK_TEXT(scheduler_day_text(now - 86400, now), "30 Dec");
	CHECK_TEXT(scheduler_day_text(now + 32 * 86400LL, now), "1 Feb 2027");

	Setup s;
	SchedulerHoursModel *model = new SchedulerHoursModel(&s.accounting);
	SchedulerTable table(model);
	model->setParent(&table);
	table.resize(800, 400);
	table.show();
	CHECK(model->columnCount() == 5 && model->currentColumn() == 3);
	auto title = [&](int column) { return model->headerData(column, Qt::Horizontal).toString(); };
	CHECK(title(2).startsWith("2026A\nended "), "%s", title(2).toUtf8().constData());
	CHECK(title(3).startsWith("2026B\nnow, to "), "%s", title(3).toUtf8().constData());
	CHECK(title(4).startsWith("2027A\nfrom "), "%s", title(4).toUtf8().constData());
	CHECK(model->headerData(2, Qt::Horizontal, SchedulerTableModel::LookRole).toInt() == SchedulerTableModel::Faded);
	CHECK(model->headerData(3, Qt::Horizontal, SchedulerTableModel::LookRole).toInt() == SchedulerTableModel::Marked);
	CHECK_TEXT(cell(&table, "2026b-022", 2), "20h00");
	CHECK_TEXT(cell(&table, "2026b-022", 4), QString(QChar(0x2013)));
	CHECK_TEXT(cell(&table, "", 2) + " " + cell(&table, "", 3) + " " + cell(&table, "", 4), "61h00 122h00 108h00");
	table.setFilter("outreach");
	CHECK_TEXT(cell(&table, "", 2), "6h00");
	table.setFilter("");

	// any semester can be edited, an ended one too
	CHECK(typeIn(&table, "2026b-017", 2, "7:15"));
	CHECK_TEXT(s.lastRequest(), "AGENT_SCHEDULER_PROJECT_2026B-017 2026A 7.25");
	s.accounting.flush();
	CHECK_TEXT(cell(&table, "2026b-017", 2), "7h15");
	CHECK_TEXT(cell(&table, "", 2), "68h15");

	// two cells of one project on their way at once, one property answers both
	s.agent.silent = true;
	CHECK(typeIn(&table, "2026b-017", 2, "1"));
	CHECK(typeIn(&table, "2026b-017", 4, "2"));
	s.agent.silent = false;
	QList<SchedulerRequest> both = s.agent.requests.mid(s.agent.requests.size() - 2);
	s.agent.onRequests(both);
	s.accounting.flush();
	CHECK_TEXT(cell(&table, "2026b-017", 2) + " " + cell(&table, "2026b-017", 4), "1h00 2h00");
	CHECK(editState(&table, "2026b-017", 2) == SchedulerTableModel::Settled && editState(&table, "2026b-017", 4) == SchedulerTableModel::Settled);

	// a new semester is a new column, the selection stays
	table.selectKey("2026b-040");
	s.accounting.addSemester("2027B", s.accounting.semesters().last().end + 1, 0, "2027A");
	s.accounting.flush();
	settle();
	CHECK(model->columnCount() == 6);
	CHECK_TEXT(cell(&table, "2026b-040", 5), "25h00");
	CHECK_TEXT(table.selectedKey(), "2026b-040");
	s.accounting.deleteSemester("2026A");
	s.accounting.flush();
	settle();
	CHECK(model->columnCount() == 5 && model->semesterOf(2) == "2026B" && model->currentColumn() == 2);
	CHECK_TEXT(table.selectedKey(), "2026b-040");
}

template <typename T> static T *shownDialog() {
	settle();
	for (QWidget *widget : QApplication::topLevelWidgets()) {
		if (T *dialog = qobject_cast<T *>(widget)) if (dialog->isVisible()) return dialog;
	}
	return nullptr;
}

/* every text of the dialog is shown whole and the space over the buttons is a small one */
static bool fits(QDialog *dialog) {
	settle();
	int bottom = 0;
	for (QLabel *label : dialog->findChildren<QLabel *>()) {
		if (!label->isVisible()) continue;
		const int needed = label->wordWrap() ? label->heightForWidth(label->width()) : label->sizeHint().height();
		// an empty line of its own is a waste, in a tile it shares the line of another text
		const bool in_tile = qobject_cast<SchedulerValueTile *>(label->parentWidget());
		if ((label->text().isEmpty() && !in_tile) || label->height() < needed || (in_tile && label->width() < label->sizeHint().width())) return false;
	}
	for (QWidget *widget : dialog->findChildren<QWidget *>()) {
		if (widget->isVisible() && !qobject_cast<QPushButton *>(widget)) bottom = qMax(bottom, widget->mapTo(dialog, QPoint(0, widget->height())).y());
	}
	const int gap = child<QPushButton>(dialog, "SchedulerDialogAccept")->y() - bottom;
	return gap >= SchedulerRequestDialog::BUTTONS_GAP && gap < 30;
}

void testProjectDialog() {
	Setup s;
	QPointer<SchedulerProjectDialog> dialog = new SchedulerProjectDialog(&s.accounting, QString(), QString(), nullptr);
	dialog->open();
	QLineEdit *id = child<QLineEdit>(dialog, "SchedulerProjectId"), *title = child<QLineEdit>(dialog, "SchedulerProjectTitle");
	QPushButton *accept = child<QPushButton>(dialog, "SchedulerDialogAccept");
	QLabel *error = child<QLabel>(dialog, "SchedulerDialogError");
	CHECK(!accept->isEnabled() && fits(dialog));
	id->setText("P 1");
	CHECK(!accept->isEnabled());
	id->setText("outreach");
	CHECK(!accept->isEnabled() && accept->toolTip().contains("already"));
	id->setText("2027A-001");
	title->setText("a | b");
	CHECK(!accept->isEnabled());
	title->setText("  Novae ");
	CHECK(accept->isEnabled());
	// refused: another client added it meanwhile
	s.agent.projects["2027a-001"].id = "2027A-001";
	accept->click();
	settle();
	CHECK(dialog && dialog->isVisible() && accept->isEnabled());
	CHECK_TEXT(error->text(), "Project '2027A-001' rejected: it exists");
	CHECK(fits(dialog));
	// a message of many lines, also in a wider dialog, and none again
	const int with_line = dialog->height();
	error->setText(QString("Project '2027A-001' rejected: a long reason of the agent. ").repeated(6));
	CHECK(fits(dialog) && dialog->height() > with_line, "%d", dialog->height());
	const int with_lines = dialog->height();
	dialog->resize(800, dialog->height());
	CHECK(fits(dialog) && dialog->height() < with_lines);
	dialog->resize(440, dialog->height());
	CHECK(fits(dialog) && dialog->height() == with_lines);
	id->setText("2027A-002");
	CHECK_TEXT(error->text(), "");
	// it waits for the answer
	s.agent.silent = true;
	accept->click();
	CHECK(!accept->isEnabled() && !id->isEnabled());
	s.agent.silent = false;
	s.agent.onRequests({ s.agent.requests.last() });
	settle();
	CHECK(!dialog, "the dialog is not deleted");
	CHECK_TEXT(s.lastRequest(), "AGENT_SCHEDULER_ADD_PROJECT PROJECT,TITLE 2027A-002,Novae");
	CHECK(s.accounting.project("2027A-002"));

	// the title of a project
	dialog = new SchedulerProjectDialog(&s.accounting, "outreach", QString(), nullptr);
	dialog->open();
	CHECK(!dialog->findChild<QLineEdit *>("SchedulerProjectId"));
	title = child<QLineEdit>(dialog, "SchedulerProjectTitle");
	CHECK_TEXT(title->text(), "Public nights");
	title->setText("Open doors");
	child<QPushButton>(dialog, "SchedulerDialogAccept")->click();
	settle();
	CHECK(!dialog);
	CHECK_TEXT(s.accounting.project("OUTREACH")->title, "Open doors");

	// the agent goes away with a dialog open
	dialog = new SchedulerProjectDialog(&s.accounting, QString(), "NEW", nullptr);
	dialog->open();
	CHECK_TEXT(child<QLineEdit>(dialog, "SchedulerProjectId")->text(), "NEW");
	s.accounting.clear();
	settle();
	CHECK(!dialog);
}

void testSemesterDialog() {
	CHECK_TEXT(SchedulerSemesterDialog::nextName("2026A"), "2026B");
	CHECK_TEXT(SchedulerSemesterDialog::nextName("2026B"), "2027A");
	CHECK_TEXT(SchedulerSemesterDialog::nextName("2026"), "2027");
	CHECK_TEXT(SchedulerSemesterDialog::nextName("spring"), "");

	Setup s;
	const qint64 last_end = s.accounting.semesters().last().end;
	QPointer<SchedulerSemesterDialog> dialog = new SchedulerSemesterDialog(&s.accounting, SchedulerSemesterDialog::Add, QString(), nullptr);
	dialog->open();
	QLineEdit *name = child<QLineEdit>(dialog, "SchedulerSemesterName");
	QDateTimeEdit *start = child<QDateTimeEdit>(dialog, "SchedulerSemesterStart"), *end = child<QDateTimeEdit>(dialog, "SchedulerSemesterEnd");
	QCheckBox *open = child<QCheckBox>(dialog, "SchedulerSemesterOpen");
	QComboBox *copy = child<QComboBox>(dialog, "SchedulerSemesterCopy");
	QPushButton *accept = child<QPushButton>(dialog, "SchedulerDialogAccept");
	// the one after the last
	CHECK_TEXT(name->text(), "2027B");
	CHECK(start->dateTime().toSecsSinceEpoch() == last_end + 1);
	CHECK(end->dateTime() == start->dateTime().addMonths(6).addSecs(-1));
	CHECK(copy->currentText() == "none" && copy->count() == 4 && copy->itemText(1) == "2027A (5 projects)", "%s", copy->itemText(1).toUtf8().constData());
	CHECK(accept->isEnabled());
	name->setText("2026a");
	CHECK(!accept->isEnabled());
	name->setText("2027B");
	end->setDateTime(start->dateTime());
	CHECK(!accept->isEnabled() && accept->toolTip().contains("after the start"));
	open->setChecked(true);
	CHECK(accept->isEnabled() && !end->isEnabled());
	copy->setCurrentIndex(1);
	accept->click();
	settle();
	CHECK(!dialog);
	CHECK_TEXT(s.lastRequest(), "AGENT_SCHEDULER_ADD_SEMESTER NAME,START,END,COPY_FROM 2027B," + SchedulerAccounting::isoTime(last_end + 1) + ",,2027A");

	// the one after an open semester ends it
	dialog = new SchedulerSemesterDialog(&s.accounting, SchedulerSemesterDialog::Add, QString(), nullptr);
	dialog->open();
	CHECK_TEXT(child<QLineEdit>(dialog, "SchedulerSemesterName")->text(), "2028A");
	CHECK(child<QLabel>(dialog, "SchedulerSemesterNote")->text().startsWith("The semester 2027B, which is open, will end at "));
	CHECK(fits(dialog));
	// refused by the agent
	child<QDateTimeEdit>(dialog, "SchedulerSemesterStart")->setDateTime(QDateTime::currentDateTimeUtc());
	child<QPushButton>(dialog, "SchedulerDialogAccept")->click();
	settle();
	CHECK(dialog && child<QLabel>(dialog, "SchedulerDialogError")->text().contains("overlaps '2026B'"));
	child<QPushButton>(dialog, "SchedulerDialogCancel")->click();
	settle();
	CHECK(!dialog);

	// edit: another semester can be chosen
	dialog = new SchedulerSemesterDialog(&s.accounting, SchedulerSemesterDialog::Edit, "2026B", nullptr);
	dialog->open();
	QComboBox *edited = child<QComboBox>(dialog, "SchedulerSemesterEdited");
	CHECK_TEXT(edited->currentText(), "2026B (current)");
	CHECK(child<QDateTimeEdit>(dialog, "SchedulerSemesterEnd")->dateTime().toSecsSinceEpoch() == s.accounting.semester("2026B")->end);
	edited->setCurrentIndex(3);
	CHECK(child<QCheckBox>(dialog, "SchedulerSemesterOpen")->isChecked());
	edited->setCurrentIndex(1);
	child<QPushButton>(dialog, "SchedulerSemesterEndNow")->click();
	CHECK(child<QLabel>(dialog, "SchedulerSemesterNote")->text().contains("will not be the current semester"));
	child<QPushButton>(dialog, "SchedulerDialogAccept")->click();
	settle();
	CHECK(!dialog);
	CHECK(s.lastRequest().startsWith("AGENT_SCHEDULER_SEMESTER_2026B START,END "), "%s", s.lastRequest().toUtf8().constData());
	CHECK(qAbs(s.accounting.semester("2026B")->end - QDateTime::currentSecsSinceEpoch()) < 5);

	// delete, asked first
	dialog = new SchedulerSemesterDialog(&s.accounting, SchedulerSemesterDialog::Edit, "2026A", nullptr);
	dialog->open();
	int requests = s.agent.requests.size();
	next_answer = false;
	child<QPushButton>(dialog, "SchedulerSemesterDelete")->click();
	CHECK(last_question.contains("Delete the semester '2026A'?") && last_question.contains("4 projects"), "%s", last_question.toUtf8().constData());
	CHECK(s.agent.requests.size() == requests && dialog);
	next_answer = true;
	child<QPushButton>(dialog, "SchedulerSemesterDelete")->click();
	settle();
	CHECK(!dialog && !s.accounting.semester("2026A"));

	// the first semester of an agent
	Setup empty(false);
	dialog = new SchedulerSemesterDialog(&empty.accounting, SchedulerSemesterDialog::Add, QString(), nullptr);
	CHECK(!child<QPushButton>(dialog, "SchedulerDialogAccept")->isEnabled());
	child<QLineEdit>(dialog, "SchedulerSemesterName")->setText("2026B");
	CHECK(child<QPushButton>(dialog, "SchedulerDialogAccept")->isEnabled());
	CHECK(child<QDateTimeEdit>(dialog, "SchedulerSemesterStart")->date().day() == 1);
	delete dialog;
}

void testAdjustDialog() {
	Setup s;
	s.accounting.setExhaustedTasks({ { "2026b-031", 2 } });
	QPointer<SchedulerAdjustDialog> dialog = new SchedulerAdjustDialog(&s.accounting, "2026b-031", nullptr);
	dialog->open();
	QComboBox *semester = child<QComboBox>(dialog, "SchedulerAdjustSemester");
	QLineEdit *time = child<QLineEdit>(dialog, "SchedulerAdjustTime"), *reason = child<QLineEdit>(dialog, "SchedulerAdjustReason");
	QComboBox *action = child<QComboBox>(dialog, "SchedulerAdjustAction");
	CHECK_TEXT(action->currentText(), "Refund");
	QLabel *used = child<QLabel>(dialog, "SchedulerAdjustUsedValue"), *used_before = child<QLabel>(dialog, "SchedulerAdjustUsedBefore");
	QLabel *left = child<QLabel>(dialog, "SchedulerAdjustLeftValue"), *left_before = child<QLabel>(dialog, "SchedulerAdjustLeftBefore");
	QLabel *note = child<QLabel>(dialog, "SchedulerAdjustNote");
	// the account as it is, until there is a time
	CHECK(used->text() == "12h45" && used_before->text().isEmpty() && left->text() == "-0h45" && left_before->text().isEmpty() && !note->isVisible());
	CHECK_TEXT(child<QLabel>(dialog, "SchedulerAdjustUsedNote")->text(), "of 12h00");
	QPushButton *accept = child<QPushButton>(dialog, "SchedulerDialogAccept");
	CHECK(semester->count() == 3 && semester->currentText() == "2026B (current)");
	CHECK(!accept->isEnabled());
	time->setText("1h30");
	CHECK_TEXT(accept->text(), "Refund");
	CHECK(used->text() == "11h15" && used_before->text() == "now 12h45" && left->text() == "0h45" && left_before->text() == "now -0h45");
	CHECK_TEXT(note->text(), "2 deferred tasks may start again");
	CHECK(note->isVisible());
	CHECK(!accept->isEnabled() && accept->toolTip() == "Give the reason");
	reason->setText("Dome half closed");
	CHECK(fits(dialog));
	CHECK(accept->isEnabled());
	action->setCurrentText("Charge");
	CHECK_TEXT(accept->text(), "Charge");
	CHECK(used->text() == "14h15" && left->text() == "-2h15" && !note->isVisible());
	action->setCurrentText("Refund");
	time->setText("13");
	CHECK(!accept->isEnabled() && accept->toolTip() == "Can not refund more than the used time");
	// never a negative used time, and the reason is seen without the tooltip
	CHECK(used->text() == "12h45" && used_before->text() == "0h15 too much" && left->text() == "-0h45" && left_before->text().isEmpty());
	CHECK(note->isVisible() && note->text() == accept->toolTip());
	CHECK(fits(dialog));
	// all of it can be refunded
	time->setText("12h45");
	CHECK(accept->isEnabled() && used->text() == "0h00" && used_before->text() == "now 12h45");
	time->setText("x");
	CHECK(!accept->isEnabled() && note->isVisible() && note->text().startsWith("'x' is not a time"));
	CHECK(used->text() == "12h45" && used_before->text().isEmpty());
	// the used time of another semester is not known here, the agent checks it
	semester->setCurrentIndex(0);
	time->setText("99");
	CHECK(accept->isEnabled());
	CHECK_TEXT(child<QLabel>(dialog, "SchedulerAdjustUsedTitle")->text(), "Hours in 2026A");
	CHECK(used->text() == "10h00" && used_before->text().isEmpty() && !left->isVisible() && note->isVisible());
	settle();
	CHECK(fits(dialog));
	accept->click();
	settle();
	CHECK(dialog && child<QLabel>(dialog, "SchedulerDialogError")->text().contains("negative"));
	semester->setCurrentIndex(1);
	CHECK(left->isVisible() && child<QLabel>(dialog, "SchedulerAdjustUsedTitle")->text() == "Used");
	time->setText("1.5");
	accept->click();
	settle();
	CHECK(!dialog);
	CHECK_TEXT(s.lastRequest(), "AGENT_SCHEDULER_ADJUST PROJECT,SEMESTER,HOURS,NOTE 2026b-031,2026B,-1.5,Dome half closed");
	s.accounting.flush();
	CHECK(s.accounting.project("2026b-031")->left == 2700);
	// a charge that takes the last time
	const SchedulerProject *project = s.accounting.project("2026b-031");
	QPointer<SchedulerAdjustDialog> last = new SchedulerAdjustDialog(&s.accounting, project->id, nullptr);
	last->open();
	child<QComboBox>(last, "SchedulerAdjustAction")->setCurrentText("Charge");
	QLabel *warning = child<QLabel>(last, "SchedulerAdjustNote");
	child<QLineEdit>(last, "SchedulerAdjustTime")->setText("0h44");
	CHECK(!warning->isVisible());
	child<QLineEdit>(last, "SchedulerAdjustTime")->setText("0h45");
	CHECK(warning->isVisible() && warning->text().startsWith("No time will be left"));
	CHECK_TEXT(child<QLabel>(last, "SchedulerAdjustLeftValue")->text(), "0h00");
	CHECK(fits(last));
	delete last;
}

void testButtons() {
	Setup s;
	QWidget window;
	SchedulerProjectButtons *buttons = new SchedulerProjectButtons(&s.accounting, &window);
	window.show();
	QToolButton *add = child<QToolButton>(buttons, "SchedulerProjectNew"), *edit = child<QToolButton>(buttons, "SchedulerProjectEdit"),
		*adjust = child<QToolButton>(buttons, "SchedulerProjectAdjust"), *remove = child<QToolButton>(buttons, "SchedulerProjectDelete");
	CHECK(add->isEnabled() && !edit->isEnabled() && !adjust->isEnabled() && !remove->isEnabled());
	buttons->setProject("2026b-031");
	CHECK(edit->isEnabled() && adjust->isEnabled() && remove->isEnabled());
	add->click();
	QPointer<QDialog> dialog = shownDialog<SchedulerProjectDialog>();
	CHECK(dialog && dialog->windowTitle() == "New project");
	delete dialog;
	edit->click();
	dialog = shownDialog<SchedulerProjectDialog>();
	CHECK(dialog && dialog->windowTitle() == "Edit project");
	delete dialog;
	adjust->click();
	dialog = shownDialog<SchedulerAdjustDialog>();
	CHECK(dialog);
	delete dialog;

	next_answer = false;
	remove->click();
	CHECK(last_question.contains("Delete the project '2026B-031 Comets'?") && last_question.contains("It has 3 tasks"), "%s", last_question.toUtf8().constData());
	CHECK(s.agent.requests.isEmpty());
	next_answer = true;
	remove->click();
	CHECK_TEXT(s.lastRequest(), "AGENT_SCHEDULER_DELETE_PROJECT PROJECT 2026B-031");
	s.accounting.flush();
	CHECK(!edit->isEnabled() && !remove->isEnabled());
	// nothing to adjust without hours
	s.accounting.addProject("NEW", "");
	s.accounting.flush();
	buttons->setProject("NEW");
	CHECK(edit->isEnabled() && !adjust->isEnabled());
}

void testPage() {
	Setup s(false);
	SchedulerProjectsPage page(&s.accounting);
	page.resize(760, 600);
	page.show();
	QCheckBox *enabled = child<QCheckBox>(&page, "SchedulerAccounting");
	QLabel *hint = child<QLabel>(&page, "SchedulerProjectsHint");
	QPushButton *tasks = child<QPushButton>(&page, "SchedulerShowTasks"), *history = child<QPushButton>(&page, "SchedulerShowHistory");
	QLineEdit *filter = child<QLineEdit>(&page, "SchedulerProjectsFilter");
	SchedulerTable *table = page.table();
	CHECK(!enabled->isChecked() && hint->isVisible() && hint->text().startsWith("There are no projects"));

	// the box shows what the agent has, not what was clicked
	s.agent.silent = true;
	enabled->click();
	CHECK(!enabled->isChecked() && s.agent.requests.size() == 1);
	s.agent.silent = false;
	enabled->click();
	s.accounting.flush();
	CHECK(enabled->isChecked());

	s.agent.fill();
	s.agent.defineAll();
	s.accounting.flush();
	CHECK(!hint->isVisible());
	CHECK(!tasks->isEnabled() && !history->isEnabled());
	// all columns are in sight and no value is cut
	settle();
	CHECK(table->horizontalHeader()->length() == table->viewport()->width(), "%d of %d", table->horizontalHeader()->length(), table->viewport()->width());
	for (int column = SchedulerAccountsModel::Hours; column <= SchedulerAccountsModel::Tasks; column++) {
		CHECK(table->columnWidth(column) >= table->sizeHintForIndex(table->model()->index(table->model()->rowCount() - 1, column)).width() && table->columnWidth(column) < 100, "column %d: %d", column, table->columnWidth(column));
	}
	filter->setText("comet");
	CHECK(table->shownKeys().size() == 1);
	// a project hidden by the filter is shown to select it
	page.selectProject("2026B-040");
	CHECK(filter->text().isEmpty() && table->selectedKey() == "2026b-040");
	CHECK(tasks->isEnabled() && history->isEnabled());
	QSignalSpy show_tasks(&page, &SchedulerProjectsPage::showTasks), show_history(&page, &SchedulerProjectsPage::showHistory);
	tasks->click();
	history->click();
	CHECK(show_tasks.size() == 1 && show_tasks[0][0].toString() == "2026B-040" && show_history.size() == 1);

	page.giveHours("outreach");
	CHECK(table->findChild<QLineEdit *>("SchedulerTableEditor") && table->selectedKey() == "outreach");
	// a project the agent does not know
	page.giveHours("UNKNOWN");
	QPointer<SchedulerProjectDialog> dialog = shownDialog<SchedulerProjectDialog>();
	CHECK(dialog && child<QLineEdit>(dialog, "SchedulerProjectId")->text() == "UNKNOWN");
	delete dialog;

	// one window, made again after it is closed
	child<QToolButton>(&page, "SchedulerShowHours")->click();
	QPointer<SchedulerHoursWindow> window = shownDialog<SchedulerHoursWindow>();
	CHECK(window);
	child<QToolButton>(&page, "SchedulerShowHours")->click();
	CHECK(page.findChildren<SchedulerHoursWindow *>().size() == 1);
	window->close();
	settle();
	CHECK(!window);
}

void testWindow() {
	Setup s;
	QPointer<SchedulerHoursWindow> window = new SchedulerHoursWindow(&s.accounting);
	window->show();
	CHECK_TEXT(window->windowTitle(), QString::fromUtf8("Semesters \u2013 Scheduler Agent"));
	SchedulerTable *table = window->table();
	// the projects are managed in the tab alone, also with a double click
	CHECK(!window->findChild<SchedulerProjectButtons *>());
	table->selectKey("2026b-022");
	QTest::keyClick(table, Qt::Key_Return);
	CHECK(!shownDialog<SchedulerProjectDialog>());
	child<QLineEdit>(window, "SchedulerHoursFilter")->setText("star");
	CHECK_TEXT(table->shownKeys().join(" "), "2026b-040");
	child<QLineEdit>(window, "SchedulerHoursFilter")->clear();

	child<QToolButton>(window, "SchedulerSemesterNew")->click();
	QPointer<SchedulerSemesterDialog> dialog = shownDialog<SchedulerSemesterDialog>();
	CHECK(dialog && dialog->windowTitle() == "New semester");
	delete dialog;
	// no project is selected, a cell is current and can be typed in
	table->setCurrentIndex(table->model()->index(0, 4));
	CHECK(table->selectionModel()->selectedIndexes().isEmpty() && table->currentIndex().column() == 4);
	CHECK(typeIn(table, "2026b-017", 4, "41"));
	CHECK_TEXT(cell(table, "2026b-017", 4), "41h00");
	table->setCurrentIndex(QModelIndex());
	// the current semester, or the one of the cell
	child<QToolButton>(window, "SchedulerSemesterEdit")->click();
	dialog = shownDialog<SchedulerSemesterDialog>();
	CHECK(dialog && child<QComboBox>(dialog, "SchedulerSemesterEdited")->currentData().toString() == "2026B");
	delete dialog;
	table->setCurrentIndex(table->model()->index(0, 4));
	child<QToolButton>(window, "SchedulerSemesterEdit")->click();
	dialog = shownDialog<SchedulerSemesterDialog>();
	CHECK(dialog && child<QComboBox>(dialog, "SchedulerSemesterEdited")->currentData().toString() == "2027A");
	delete dialog;

	// it closes when the agent goes away
	s.accounting.clear();
	settle();
	CHECK(!window);
}
