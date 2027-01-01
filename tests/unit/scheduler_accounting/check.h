// The checks of the tests of the project time accounting.
#ifndef CHECK_H
#define CHECK_H

#include <QObject>
#include <QString>
#include <cstdio>

extern int checks;
extern int failures;

#define CHECK(condition, ...) do { \
	checks++; \
	if (!(condition)) { \
		failures++; \
		fprintf(stderr, "FAIL %s:%d: %s:", __FILE__, __LINE__, #condition); \
		fprintf(stderr, " " __VA_ARGS__); \
		fprintf(stderr, "\n"); \
	} \
} while (0)

#define CHECK_TEXT(shown, expected) do { \
	QString shown_text = (shown), expected_text = (expected); \
	CHECK(shown_text == expected_text, "'%s', not '%s'", shown_text.toUtf8().constData(), expected_text.toUtf8().constData()); \
} while (0)

// the answer of the next questions and the text of the last one; see main.cpp
extern bool next_answer;
extern QString last_question;

// a cell of a table as the user sees it: the text of the row with the key, in the column
class SchedulerTable;
QString cell(SchedulerTable *table, const QString& key, int column);
// types a value in a field of a table and presses Enter, as the user does; false when it can not be edited
bool typeIn(SchedulerTable *table, const QString& key, int column, const QString& text);
// the child of a widget with the name, a failed check when it has none
template <typename T> T *child(QObject *parent, const char *name) {
	T *found = parent->findChild<T *>(name);
	CHECK(found, "no %s", name);
	return found;
}
void settle(int ms = 0);

void testHours();
void testAccounting();
void testFilterField();
void testProjectField();
void testUsage();
void testValueTile();
void testTable();
void testStrip();
void testAccountsModel();
void testHoursModel();
void testProjectDialog();
void testSemesterDialog();
void testAdjustDialog();
void testButtons();
void testPage();
void testWindow();
void testSchedulerView();
void testMemory();
void makeShots(const QString& dir);

#endif
