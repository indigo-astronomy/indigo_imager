// Unit tests of the project time accounting of the Scheduler tab of AIN.
//
//   scheduler_accounting_test           all tests but the memory test
//   scheduler_accounting_test memory    the memory test, about half a minute
//   scheduler_accounting_test shots DIR pictures of the widgets in the style of AIN

#include "check.h"
#include "SchedulerTable.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QLineEdit>
#include <QMessageBox>
#include <QTest>
#include <QThread>
#include <QVersionNumber>

int checks = 0;
int failures = 0;
bool next_answer = true;
QString last_question;

// the questions are answered at once, in place of those of Qt
QMessageBox::StandardButton QMessageBox::question(QWidget *, const QString&, const QString& text, QMessageBox::StandardButtons, QMessageBox::StandardButton) {
	last_question = text;
	return next_answer ? QMessageBox::Yes : QMessageBox::No;
}

void settle(int ms) {
	QElapsedTimer timer;
	timer.start();
	do {
		QCoreApplication::processEvents();
		QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
		if (ms) QThread::msleep(1);
	} while (timer.elapsed() < ms);
}

QString cell(SchedulerTable *table, const QString& key, int column) {
	int row = key.isEmpty() ? table->tableModel()->totalRow() : table->tableModel()->rowOf(key);
	return row < 0 ? QString("no row") : table->viewIndex(table->tableModel()->index(row, column)).data().toString();
}

bool typeIn(SchedulerTable *table, const QString& key, int column, const QString& text) {
	if (!table->editField(key, column)) return false;
	QLineEdit *edit = table->findChild<QLineEdit *>("SchedulerTableEditor");
	if (!edit) return false;
	edit->selectAll();
	if (text.isEmpty()) QTest::keyClick(edit, Qt::Key_Delete);
	else QTest::keyClicks(edit, text);
	QTest::keyClick(edit, Qt::Key_Return);
	settle();
	return true;
}

int main(int argc, char *argv[]) {
	qputenv("QT_QPA_PLATFORM", "offscreen");
	QApplication app(argc, argv);
	const QString mode = app.arguments().value(1);
	if (mode == "shots") {
		// the one Ain takes for this version of Qt
		QFile style(QVersionNumber::fromString(qVersion()) >= QVersionNumber(5, 13, 0) ? ":qdarkstyle/style-5.13.qss" : ":qdarkstyle/style.qss");
		if (style.open(QIODevice::ReadOnly | QIODevice::Text)) app.setStyleSheet(style.readAll());
		makeShots(app.arguments().value(2, "."));
		return 0;
	}
	if (mode == "memory") {
		testMemory();
	} else {
		testHours();
		testAccounting();
		testFilterField();
		testProjectField();
		testUsage();
		testValueTile();
		testTable();
		testStrip();
		testAccountsModel();
		testHoursModel();
		testProjectDialog();
		testSemesterDialog();
		testAdjustDialog();
		testButtons();
		testPage();
		testWindow();
		testSchedulerView();
	}
	fprintf(stderr, "%d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
