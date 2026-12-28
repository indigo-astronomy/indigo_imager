// Unit test of the scheduler task editor of AIN.
//
// The example tasks of INDIGO_SCHEDULER_GUIDE.md are loaded into the editor: a
// task the visual editor can show must come out with the same header and the
// same steps, and a task it can not show must stay complete as text.

#include <QApplication>
#include <QAbstractSpinBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QDateTime>
#include <QComboBox>
#include <QTabWidget>
#include <QFile>
#include <QRegularExpression>
#include <QTextStream>
#include <cstdio>

#include "SchedulerTask.h"
#include "SchedulerTaskForm.h"
#include "SchedulerTaskEditor.h"
#include "SchedulerAltitudeChart.h"
#include "SchedulerProperty.h"
#include "SchedulerOrbit.h"
#include "SchedulerOrbitSearch.h"
#include "SchedulerOrbitEditor.h"
#include <QDateTimeEdit>
#include <QDialogButtonBox>
#include "widget_state.h"
#include <QTemporaryDir>
#include "IndigoSequence.h"
#include "IndigoSequenceItem.h"
#include "IndigoSequenceParser.h"
#include "QLineEditSG.h"
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QTest>
#include <QJsonObject>
#include <QJsonDocument>
#include <QToolButton>
#include "QLineEditSG.h"

static int failures = 0;
static int checks = 0;

#define CHECK(condition, ...) do { \
	checks++; \
	if (!(condition)) { \
		failures++; \
		fprintf(stderr, "FAIL %s:%d: %s: ", __FILE__, __LINE__, #condition); \
		fprintf(stderr, __VA_ARGS__); \
		fprintf(stderr, "\n"); \
	} \
} while (0)

static QByteArray u(const QString& s) { return s.toUtf8(); }

/* the same steps and the same parameter values */
static QString sameBody(const QString& a, const QString& b) {
	IndigoSequenceParser parser;
	return IndigoSequenceParser::compareCalls(parser.parse(a), parser.parse(b));
}

static QStringList guideTasks() {
	QFile file(SCHEDULER_GUIDE);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		return QStringList();
	}
	QString guide = QTextStream(&file).readAll();
	QStringList tasks;
	QRegularExpression block("```(?:js|javascript)\\n(.*?)```", QRegularExpression::DotMatchesEverythingOption);
	auto it = block.globalMatch(guide);
	while (it.hasNext()) {
		QString code = it.next().captured(1);
		if (code.trimmed().startsWith("// @task")) {
			tasks.append(code);
		}
	}
	return tasks;
}

static void testSplit() {
	SchedulerTask task = SchedulerTask::fromText(
		"\xEF\xBB\xBF// @task   M31 LRGB\n"
		"//\n"
		"// @Priority high 80\n"
		"// my notes\n"
		"// @target 1 2\n"
		"var sequence = new Sequence(scheduler_task.name);\n");
	CHECK(task.name() == "M31 LRGB", "name '%s'", u(task.name()).constData());
	CHECK(task.value("priority") == "high 80", "keys are lower case");
	CHECK(!task.has("target"), "the header ends at a plain comment");
	CHECK(task.body().startsWith("// my notes"), "body '%s'", u(task.body()).constData());

	SchedulerTask built;
	built.set("task", "A");
	built.set("duration", "5");
	built.setBody("var sequence = new Sequence(scheduler_task.name);\nsequence.start();");
	QString text = built.toText();
	CHECK(text == "// @task     A\n// @duration 5\n\nvar sequence = new Sequence(scheduler_task.name);\nsequence.start();\n", "toText '%s'", u(text).constData());
	SchedulerTask again = SchedulerTask::fromText(text);
	CHECK(again.header() == built.header() && again.body() == built.body() + "\n", "round trip");
}

static void testLabels() {
	QStringList columns = scheduler_label_columns("2026-11-20 20:44-21:10 | M31 LRGB | run 1 | task | PREEMPTED | by SN | 2026abc");
	CHECK(columns.size() == 6, "six columns");
	CHECK(columns[1] == "M31 LRGB" && columns[4] == "PREEMPTED", "columns");
	CHECK(columns[5] == "by SN | 2026abc", "the reason keeps its separators: '%s'", u(columns[5]).constData());
	columns = scheduler_label_columns("Park | HOOK | hook shutdown | - | - | -");
	CHECK(columns[3].isEmpty() && columns[5].isEmpty(), "'-' is an empty column");
	columns = scheduler_label_columns("Park | HOOK | hook shutdown | - | - | - | -", 7);
	CHECK(columns.size() == 7 && columns[5].isEmpty() && columns[6].isEmpty(), "seven columns of a task: '%s'", u(columns.join("|")).constData());
	columns = scheduler_label_columns("South | UNREACHABLE | normal 50 | run 0/1 | retries left 0 | 0h01 estimated | never rises above the horizon", 7);
	CHECK(columns[5] == "0h01 estimated" && columns[6] == "never rises above the horizon", "the reason of a task is its own column");
	columns = scheduler_label_columns("Old | QUEUED | normal 50 | run 0/1 | retries left 0 | 0h01 estimated", 7);
	CHECK(columns.size() == 7 && columns[6].isEmpty(), "an older agent without the reason");
}

static void testHistoryFilter() {
	CHECK(scheduler_copy_name("M31") == "M31 copy", "a copy is named after the task");
	CHECK(scheduler_copy_name(" M31 ") == "M31 copy", "without the blanks around the name");
	CHECK(scheduler_copy_name(QString(40, 'a')) == QString(35, 'a') + " copy", "a long name is cut to fit 40 bytes");
	CHECK(scheduler_copy_name(QString(34, 'a') + " b") == QString(34, 'a') + " copy", "no blank is left before copy");
	CHECK(scheduler_copy_name(QString::fromUtf8("\xc3\xa9").repeated(20)).toUtf8().size() == 39, "bytes are counted, not characters");
	CHECK(scheduler_copy_name(QString::fromUtf8("\xf0\x9f\x8c\x8c").repeated(10)) == QString::fromUtf8("\xf0\x9f\x8c\x8c").repeated(8) + " copy", "a character is not split");
	{
		QString copy = scheduler_copy_task("// @task     M31\n// @duration 1\n\nvar s = 1;\n");
		SchedulerTask task = SchedulerTask::fromText(copy);
		CHECK(task.name() == "M31 copy" && task.value("duration") == "1" && task.body().contains("var s = 1;"), "a copy of a task keeps all but its name");
	}
	CHECK(scheduler_history_matches("", "#15.1", "Jellyfish Nebula"), "an empty filter passes every row");
	CHECK(scheduler_history_matches("  ", "E3", "Stopped"), "so does a blank one");
	CHECK(scheduler_history_matches("Jelly", "#15.1", "Jellyfish Nebula"), "a part of the name");
	CHECK(scheduler_history_matches("jelly", "#15.1", "Jellyfish Nebula"), "ignoring case");
	CHECK(scheduler_history_matches("nebula", "#15.1", "Jellyfish Nebula"), "anywhere in the name");
	CHECK(!scheduler_history_matches("Jelly", "#16.1", "Rosette"), "another name");
	CHECK(scheduler_history_matches("stop", "E3", "Stopped"), "an event by its name");
	CHECK(scheduler_history_matches("#1", "#1.1", "A") && scheduler_history_matches("#1", "#10.1", "A") && scheduler_history_matches("#1", "#11.2", "A"), "#1 is every run of the tasks whose ID starts with 1");
	CHECK(!scheduler_history_matches("#1", "#21.1", "A") && !scheduler_history_matches("#15", "#1.5", "A"), "only from its start");
	CHECK(scheduler_history_matches("#15.", "#15.3", "A") && !scheduler_history_matches("#15.", "#150.3", "A"), "#15. is every run of the task 15 alone");
	CHECK(scheduler_history_matches("#15.1", "#15.1", "A") && scheduler_history_matches("#15.1", "#15.10", "A") && !scheduler_history_matches("#15.1", "#15.2", "A"), "#15.1 is the runs that start with 1");
	CHECK(scheduler_history_matches("#", "#7.2", "A"), "# alone is every run");
	CHECK(!scheduler_history_matches("#", "E3", "Stopped") && !scheduler_history_matches("#15", "E3", "Stopped"), "an event has no task ID");
	CHECK(!scheduler_history_matches("#15", "#16.1", "#15 Nebula"), "an ID is not looked for in the name");
	CHECK(scheduler_task_matches("", "#15", "A") && scheduler_task_matches(" ", "#15", "A") && scheduler_task_matches("#", "#15", "A"), "an empty filter and # alone pass every task");
	CHECK(scheduler_task_matches("nebula", "#15", "Jellyfish Nebula") && !scheduler_task_matches("nebula", "#16", "Rosette"), "a task by a part of its name, ignoring case");
	CHECK(scheduler_task_matches("#1", "#1", "A") && scheduler_task_matches("#1", "#10", "A") && scheduler_task_matches("#1", "#11", "A") && !scheduler_task_matches("#1", "#21", "A"), "tasks by the start of their ID");
	CHECK(!scheduler_task_matches("#15", "#1", "A") && scheduler_task_matches("#1.", "#1", "A") && !scheduler_task_matches("#1.", "#10", "A"), "with a dot only that task");
	CHECK(scheduler_task_matches("#15.2", "#15", "A") && scheduler_task_matches("#15.", "#15", "A") && !scheduler_task_matches("#15.2", "#152", "A"), "a run ID finds its task");
}

static void testForm() {
	SchedulerTaskForm form;
	QList<QPair<QString, QString>> header = {
		{ "task", "SS Cyg" }, { "priority", "high 20" }, { "target", "21:42:42.8 +43:35:10" },
		{ "altitude", ">= 30" }, { "airmass", "< 2.5" }, { "ha", "-2 .. 2" }, { "moon", "> 40 width 7" },
		{ "illumination", "< 60" }, { "twilight", "nautical" }, { "window", "20:00 .. 04:00" },
		{ "duration", "5" }, { "repeat", "10 every 30" }, { "retry", "3 after 5" }, { "preempted", "fail" },
		{ "enabled", "no" }, { "defaults", "no" }, { "folder", "SS Cyg" }, { "observer", "Jane Doe" }, { "pi", "Prof. Smith" }, { "project", "SURVEY-7" }
	};
	QString error;
	CHECK(form.setHeader(header, &error), "all keys: %s", u(error).constData());
	CHECK(form.header() == header, "unchanged values are written as loaded");

	QList<QPair<QString, QString>> absolute = { { "task", "A" }, { "window", "2026-11-20 21:00 .." } };
	CHECK(form.setHeader(absolute, &error) && form.header() == absolute, "absolute window from a time on: %s", u(error).constData());
	QList<QPair<QString, QString>> until = { { "task", "A" }, { "window", ".. 2026-11-21 02:30" } };
	CHECK(form.setHeader(until, &error) && form.header() == until, "absolute window until a time: %s", u(error).constData());

	CHECK(!form.setHeader({ { "task", "A" }, { "bogus", "1" } }, &error), "unknown key");
	CHECK(!form.setHeader({ { "task", "A" }, { "window", "2026-11-20 21:00 .. 03:00" } }, &error), "mixed window forms");
	CHECK(!form.setHeader({ { "task", "A" }, { "altitude", "30" } }, &error), "a missing operator");
	CHECK(!form.setHeader({ { "task", "A" }, { "priority", "normal 50.5" } }, &error), "a level the form can not show");
	CHECK(form.header() == (QList<QPair<QString, QString>>{ { "task", "" } }), "a rejected header resets the form");
}

static void testGuideTasks() {
	QStringList tasks = guideTasks();
	CHECK(tasks.size() >= 10, "the guide has its example tasks (%d found in %s)", int(tasks.size()), SCHEDULER_GUIDE);
	int visual = 0;
	for (const QString& text : tasks) {
		SchedulerTaskEditor editor;
		editor.loadTask(text, "x");
		SchedulerTask original = SchedulerTask::fromText(text);
		SchedulerTask shown = SchedulerTask::fromText(editor.taskText());
		if (editor.isVisualMode()) {
			visual++;
			CHECK(shown.header() == original.header(), "header of '%s':\n%s", u(original.name()).constData(), u(editor.taskText()).constData());
			// a header-only example gets an empty sequence
			QString difference = original.body().trimmed().isEmpty() ? QString() : sameBody(original.body(), shown.body());
			CHECK(difference.isEmpty(), "body of '%s': %s", u(original.name()).constData(), u(difference).constData());
			CHECK(shown.body().contains("new Sequence(scheduler_task.name)"), "the sequence is named after the task");
			CHECK(!editor.isModified(), "a loaded task is not modified");
		} else {
			CHECK(editor.taskText() == text, "'%s' is kept as text unchanged", u(original.name()).constData());
		}
	}
	CHECK(visual >= tasks.size() - 2, "most guide tasks are shown visually (%d of %d)", visual, int(tasks.size()));
	fprintf(stderr, "guide tasks: %d, visual: %d\n", int(tasks.size()), visual);
}

static void testSubdirectory() {
	const char *with_subdirectory =
		"// @task A\n\n"
		"var sequence = new Sequence(scheduler_task.name);\n"
		"sequence.set_directory(\"/data/images\");\n"
		"sequence.set_subdirectory(\"targets/%o\");\n"
		"sequence.capture_batch(1, 10);\n"
		"sequence.start();\n";
	IndigoSequenceParser parser;
	QVector<FunctionCall> calls = parser.parse(SchedulerTask::fromText(with_subdirectory).body());
	CHECK(calls.size() == 5 && calls[2].functionName == "set_subdirectory" && calls[2].parameters == QStringList("\"targets/%o\""),
		"set_subdirectory() is a step with its subfolder: %s", calls.size() > 2 ? u(calls[2].parameters.join(",")).constData() : "");
	CHECK(parser.unparsedCode().isEmpty(), "and nothing is left unparsed");
	SchedulerTaskEditor editor;
	editor.loadTask(with_subdirectory, "A");
	CHECK(editor.isVisualMode(), "a task with set_subdirectory() is shown with the steps");
	CHECK(editor.taskText() == with_subdirectory, "and written back unchanged:\n%s", u(editor.taskText()).constData());
}

static void testFallback() {
	const char *with_code =
		"// @task A\n\n"
		"var sequence = new Sequence(scheduler_task.name);\n"
		"if (scheduler_task.run > 1) {\n\tsequence.focus(5);\n}\n"
		"sequence.capture_batch(1, 10);\n"
		"sequence.start();\n";
	SchedulerTaskEditor editor;
	editor.loadTask(with_code, "A");
	CHECK(!editor.isVisualMode(), "JavaScript besides steps is edited as text");
	CHECK(editor.taskText() == with_code, "and kept unchanged");

	const char *with_comment =
		"// @task A\n\n"
		"// focus first\n"
		"var sequence = new Sequence(scheduler_task.name);\n"
		"sequence.focus(5);\n"
		"sequence.start();\n";
	editor.loadTask(with_comment, "A");
	CHECK(editor.isVisualMode(), "a comment alone on its line is shown with the steps");
	CHECK(editor.taskText() == with_comment, "and kept in its place");

	const char *comments_everywhere =
		"// @task A\n\n"
		"// before the sequence\n"
		"var s = new Sequence(scheduler_task.name);\n"
		"// the focus\n"
		"//   indented, with { braces } and (parentheses); and \"quotes\"\n"
		"s.focus(5);\n"
		"s.repeat(2, function() {\n"
		"\t// in the repeat\n"
		"\ts.capture_batch(1, 10);\n"
		"\t// at the end of the repeat\n"
		"});\n"
		"// an omitted step\n"
		"//* s.wait(3);\n"
		"// before start\n"
		"s.start();\n"
		"// after start\n";
	editor.loadTask(comments_everywhere, "A");
	CHECK(editor.isVisualMode(), "comments before, between, in a repeat and after the steps are shown with them");
	CHECK(editor.taskText() == comments_everywhere, "and kept where they are");

	const char *omitted_repeat =
		"// @task A\n\n"
		"var sequence = new Sequence(scheduler_task.name);\n"
		"// an omitted repeat\n"
		"//* sequence.repeat(2, function() {\n"
		"\t// in the omitted repeat\n"
		"\t//* sequence.wait(1);\n"
		"//* });\n"
		"sequence.start();\n";
	editor.loadTask(omitted_repeat, "A");
	CHECK(editor.isVisualMode(), "comments in an omitted repeat are shown with the steps");
	CHECK(editor.taskText() == omitted_repeat, "and kept, not omitted");

	const char *split_call =
		"// @task A\n\n"
		"var sequence = new Sequence(scheduler_task.name);\n"
		"sequence.wait(\n"
		"\t// seconds\n"
		"\t5);\n"
		"sequence.start();\n";
	IndigoSequenceParser split_parser;
	QVector<FunctionCall> split_calls = split_parser.parse(SchedulerTask::fromText(split_call).body());
	CHECK(split_calls.size() == 3 && split_calls[1].functionName == "wait" && split_calls[1].parameters == QStringList("5") && split_calls[1].comments.isEmpty(),
		"a comment in a call split over lines is not taken for a step or a parameter");
	CHECK(split_parser.unparsedCode() == QStringList("// seconds"), "it is code the steps can not show");
	editor.loadTask(split_call, "A");
	CHECK(!editor.isVisualMode(), "so the task is edited as text");
	CHECK(editor.taskText() == split_call, "and kept unchanged");

	const char *empty_comment =
		"// @task A\n"
		"//\n"
		"// Notes: focus first\n"
		"var sequence = new Sequence(scheduler_task.name);\n"
		"sequence.focus(5);\n"
		"sequence.start();\n";
	editor.loadTask(empty_comment, "A");
	CHECK(editor.isVisualMode() && editor.taskText().contains("//\n// Notes: focus first\nvar sequence"), "an empty comment after the header is kept with the comments of the body");

	editor.loadTask(comments_everywhere, "A");
	IndigoSequence *steps = editor.findChild<IndigoSequence*>();
	while (steps && steps->itemCount() > 0) {
		steps->removeItem(steps->getItemAt(0));
	}
	QString emptied = editor.taskText();
	CHECK(steps && !emptied.contains("// before") && !emptied.contains("// after start") && emptied.contains("var sequence = new Sequence("), "without steps the comments and the variable of the loaded task go");

	const char *trailing_comment =
		"// @task A\n\n"
		"var sequence = new Sequence(scheduler_task.name);\n"
		"sequence.focus(5); // after the code\n"
		"sequence.start();\n";
	editor.loadTask(trailing_comment, "A");
	CHECK(!editor.isVisualMode(), "a comment after code on its line is edited as text");
	CHECK(editor.taskText() == trailing_comment, "and kept unchanged");

	const char *bad_header = "// @task A\n// @window 21:00 .. 2026-01-01 03:00\n\nvar sequence = new Sequence(scheduler_task.name);\nsequence.start();\n";
	editor.loadTask(bad_header, "A");
	CHECK(!editor.isVisualMode(), "a header the form can not show is edited as text");
}

static void testBuild() {
	SchedulerTaskEditor editor;
	SchedulerTaskForm *form = editor.findChild<SchedulerTaskForm*>();
	IndigoSequence *body = editor.findChild<IndigoSequence*>();
	CHECK(form && body && body->isTaskMode(), "the editor has a form and a task body");
	if (!form || !body) return;

	QString error;
	CHECK(form->setHeader({ { "task", "M31" }, { "target", "00:42:44.3 +41:16:09" } }, &error), "%s", u(error).constData());
	IndigoSequenceItem *go = new IndigoSequenceItem("precise_goto", body);
	body->addItem(go);
	CHECK(go->isTargetBound(), "a new target step uses the task target");
	IndigoSequenceItem *guide = new IndigoSequenceItem("start_guiding", body);
	guide->setParameter(0, 0);
	body->addItem(guide);
	IndigoSequenceItem *batch = new IndigoSequenceItem("capture_batch", body);
	batch->setParameter(0, 20);
	batch->setParameter(1, 300);
	body->addItem(batch);

	QString text = editor.taskText();
	SchedulerTask task = SchedulerTask::fromText(text);
	CHECK(task.name() == "M31", "name");
	CHECK(task.body().contains("sequence.precise_goto(1, scheduler_task.ra, scheduler_task.dec);"), "body:\n%s", u(task.body()).constData());
	CHECK(task.body().contains("sequence.start_guiding();"), "an optional exposure at its minimum is left out:\n%s", u(task.body()).constData());
	CHECK(task.body().contains("sequence.capture_batch(20, 300);"), "body:\n%s", u(task.body()).constData());
	CHECK(editor.isModified(), "a built task is modified");

	// the text shows the same task in the visual editor again
	SchedulerTaskEditor again;
	again.loadTask(text, QString());
	CHECK(again.isVisualMode() && again.taskText() == text, "round trip:\n%s\n---\n%s", u(text).constData(), u(again.taskText()).constData());

	// bound coordinates follow the item when it is unbound and bound again
	go->setTargetBound(false);
	go->setParameter(1, "00:42:44.3");
	CHECK(qAbs(go->getParameter(1).toDouble() - 0.712306) < 1e-4, "sexagesimal RA: %f", go->getParameter(1).toDouble());

	// the link button of the step does the same and shows it
	QToolButton *link = go->findChild<QToolButton*>("TaskLinkButton");
	CHECK(link && !link->isChecked(), "the link is off with own coordinates");
	if (!link) return;
	CHECK(link->toolTip() == "Use task coordinates", "its tooltip says what a click does: %s", u(link->toolTip()).constData());
	link->click();
	CHECK(go->isTargetBound() && link->isChecked(), "a click links the step to the target of the task");
	CHECK(link->toolTip() == "Enter own coordinates", "and the tooltip changes: %s", u(link->toolTip()).constData());
	CHECK(editor.taskText() == text, "the task is as built:\n%s", u(editor.taskText()).constData());
	link->click();
	CHECK(!go->isTargetBound() && !link->isChecked(), "and a second one releases it");
	CHECK(!batch->findChild<QToolButton*>("TaskLinkButton"), "a step without a target has no link");

	// the fields of the coordinates are narrow, the longest coordinate still fits
	for (QLineEditSG *field : go->findChildren<QLineEditSG*>()) {
		field->setText("+00:00:00.00");
		CHECK(field->fontMetrics().horizontalAdvance(field->text()) + 8 <= field->width(), "a coordinate fits in %d pixels", field->width());
	}
}

static QCheckBox *checkBox(QWidget *parent, const QString& text) {
	for (QCheckBox *box : parent->findChildren<QCheckBox*>()) {
		if (box->text() == text) return box;
	}
	return nullptr;
}

/* the target of the Scheduling page and its goto in the steps */
static void testTargetGoto() {
	const char *with_slew =
		"// @task  M31\n"
		"// @target 00:42:44.30 +41:16:09.00\n\n"
		"var sequence = new Sequence(scheduler_task.name);\n"
		"sequence.wait(1);\n"
		"sequence.slew(\"1:00:00\", \"20:00:00\");\n"
		"sequence.capture_batch(2, 10);\n"
		"sequence.slew(\"2:00:00\", \"30:00:00\");\n"
		"sequence.start();\n";
	SchedulerTaskEditor editor;
	editor.loadTask(with_slew, "M31");
	SchedulerTaskForm *form = editor.findChild<SchedulerTaskForm*>();
	QCheckBox *precise = form ? checkBox(form, "precise") : nullptr;
	CHECK(editor.isVisualMode() && precise, "the target has a precise goto option");
	if (!precise) return;
	CHECK(!precise->isChecked(), "a slew is not a precise goto");

	QDoubleSpinBox *exposure = nullptr;
	for (QDoubleSpinBox *spin : form->findChildren<QDoubleSpinBox*>()) {
		if (spin->suffix() == " s") exposure = spin;
	}
	CHECK(exposure, "the precise goto has an exposure");
	if (!exposure) return;
	exposure->setValue(5);
	precise->click();
	QString body = SchedulerTask::fromText(editor.taskText()).body();
	CHECK(body.contains("sequence.wait(1);\nsequence.precise_goto(5, scheduler_task.ra, scheduler_task.dec);\nsequence.capture_batch(2, 10);"),
		"the first slew becomes a precise goto to the target:\n%s", u(body).constData());
	CHECK(body.contains("sequence.slew(\"2:00:00\", \"30:00:00\");") || body.contains("sequence.slew(2, 30);"), "the second goto is kept:\n%s", u(body).constData());

	precise->click();
	body = SchedulerTask::fromText(editor.taskText()).body();
	CHECK(body.contains("sequence.wait(1);\nsequence.slew(scheduler_task.ra, scheduler_task.dec);"), "unchecked it is a slew:\n%s", u(body).constData());

	// a task without a goto gets one as the first step when the target is set
	const char *without_goto =
		"// @task A\n\n"
		"var sequence = new Sequence(scheduler_task.name);\n"
		"sequence.capture_batch(2, 10);\n"
		"sequence.start();\n";
	editor.loadTask(without_goto, "A");
	QLineEditSG *ra = nullptr, *dec = nullptr;
	for (QLineEditSG *edit : form->findChildren<QLineEditSG*>()) {
		if (edit->sgMode() == QLineEditSG::RA) ra = edit; else dec = edit;
	}
	CHECK(ra && dec, "the target has RA and Dec");
	if (!ra || !dec) return;
	checkBox(form, "Target")->click();
	CHECK(!SchedulerTask::fromText(editor.taskText()).body().contains("slew"), "no goto before the target has coordinates");
	ra->setText("10:00:00");
	emit ra->textEdited(ra->text());
	emit ra->editingFinished();
	dec->setText("+20:00:00");
	emit dec->textEdited(dec->text());
	emit dec->editingFinished();
	body = SchedulerTask::fromText(editor.taskText()).body();
	CHECK(body.contains("Sequence(scheduler_task.name);\nsequence.slew(scheduler_task.ra, scheduler_task.dec);\nsequence.capture_batch(2, 10);"),
		"a slew to the target is the first step:\n%s", u(body).constData());

	// a loaded precise goto is shown
	const char *with_precise =
		"// @task   B\n"
		"// @target 10:00:00.00 +20:00:00.00\n\n"
		"var sequence = new Sequence(scheduler_task.name);\n"
		"sequence.precise_goto(3, scheduler_task.ra, scheduler_task.dec);\n"
		"sequence.start();\n";
	editor.loadTask(with_precise, "B");
	CHECK(precise->isChecked() && exposure->value() == 3, "the precise goto of the steps is shown");
	CHECK(editor.taskText() == with_precise, "loading does not change the steps:\n%s", u(editor.taskText()).constData());
}

/* @motion and the track rate steps */
static void testMotion() {
	const char *comet =
		"// @task   C2025A1\n"
		"// @target 10:25:55.60 +35:07:23.00\n"
		"// @motion 45.2 -12.80 ARCSEC/H\n\n"
		"var sequence = new Sequence(scheduler_task.name);\n"
		"sequence.slew(scheduler_task.ra, scheduler_task.dec);\n"
		"sequence.set_track_rate(\"SIDEREAL\");\n"
		"sequence.set_object_motion(scheduler_task.ra_rate, scheduler_task.dec_rate, scheduler_task.rate_unit);\n"
		"sequence.repeat(2, function() {\n"
		"\tsequence.set_object_motion(45.2, -12.80001234, \"min\");\n"
		"});\n"
		"sequence.set_track_rate_offset(0.01234567, -2);\n"
		"sequence.reset_track_rate_offset();\n"
		"sequence.start();\n";
	SchedulerTaskEditor editor;
	editor.loadTask(comet, "C2025A1");
	CHECK(editor.isVisualMode(), "a task with @motion and the track rate steps is shown with the steps");
	CHECK(editor.taskText() == comet, "and written back unchanged:\n%s", u(editor.taskText()).constData());

	SchedulerTaskForm *form = editor.findChild<SchedulerTaskForm*>();
	QDoubleSpinBox *ra = form->findChild<QDoubleSpinBox*>("TaskField_motion_0");
	QDoubleSpinBox *dec = form->findChild<QDoubleSpinBox*>("TaskField_motion_1");
	QComboBox *unit = form->findChild<QComboBox*>("TaskField_motion_3");
	CHECK(ra && dec && unit, "the motion has two rates and a unit");
	if (!ra || !dec || !unit) return;
	CHECK(ra->text() == ra->locale().toString(45.2) && dec->value() == -12.8 && unit->currentText() == "arcsec/h", "the motion is shown: %s", u(ra->text()).constData());
	ra->setValue(0.00001);
	CHECK(SchedulerTask::fromText(editor.taskText()).value("motion") == "0.00001 -12.8 arcsec/h", "a small rate has no exponent: %s",
		u(SchedulerTask::fromText(editor.taskText()).value("motion")).constData());
	unit->setCurrentText("arcsec/s");
	CHECK(ra->maximum() == 3600 && dec->minimum() == -3600, "the limit is 3600 arcsec/s");
	unit->setCurrentText("arcsec/min");
	CHECK(ra->maximum() == 216000, "in the selected unit");
	for (const char *bad : { "1 2", "1 2 arcsec", "3600.1 0 arcsec/s", "1e3 0 arcsec/h", "x 0 arcsec/h" }) {
		QString error;
		SchedulerTaskForm plain;
		CHECK(!plain.setHeader({ { "task", "A" }, { "target", "1 2" }, { "motion", bad } }, &error) && error.contains("@motion"), "@motion %s is refused", bad);
	}

	// RA and Dec are placeholders, an empty rate is 0 and a 0 of the task is shown
	const QString fixed = "// @task A\n// @target 10:00:00.00 +20:00:00.00\n\nvar sequence = new Sequence(scheduler_task.name);\nsequence.start();\n";
	editor.loadTask(fixed, "A");
	QLineEdit *ra_edit = ra->findChild<QLineEdit*>(), *dec_edit = dec->findChild<QLineEdit*>();
	CHECK(ra_edit->placeholderText() == "RA" && dec_edit->placeholderText() == "Dec" && ra->text().isEmpty() && dec->text().isEmpty(), "without a motion the placeholders are shown: '%s' '%s'", u(ra->text()).constData(), u(dec->text()).constData());
	auto header_motion = [&editor]() { return SchedulerTask::fromText(editor.taskText()).value("motion"); };
	checkBox(form, "Motion")->click();
	CHECK(header_motion() == "0 0 arcsec/h" && ra->text().isEmpty(), "an empty rate is 0: %s", u(header_motion()).constData());
	QTest::keyClicks(ra, "5");
	QTest::keyClick(ra, Qt::Key_Return);
	CHECK(ra->text() == "5" && header_motion() == "5 0 arcsec/h" && dec->text().isEmpty(), "a typed rate is shown: '%s' %s", u(ra->text()).constData(), u(header_motion()).constData());
	QTest::keyClick(ra, Qt::Key_A, Qt::ControlModifier);
	QTest::keyClick(ra, Qt::Key_Delete);
	QTest::keyClick(ra, Qt::Key_Return);
	CHECK(ra->text().isEmpty() && header_motion() == "0 0 arcsec/h", "a deleted rate is empty and 0: '%s' %s", u(ra->text()).constData(), u(header_motion()).constData());
	QTest::keyClicks(ra, "0");
	QTest::keyClick(ra, Qt::Key_Return);
	CHECK(ra->text() == "0", "a typed 0 stays: '%s'", u(ra->text()).constData());
	editor.loadTask(QString(fixed).replace("\n\nvar", "\n// @motion 5 0 arcsec/h\n\nvar"), "A");
	CHECK(ra->text() == "5" && dec->text() == "0", "a 0 of the task is shown: '%s' '%s'", u(ra->text()).constData(), u(dec->text()).constData());
	editor.loadTask(fixed, "A");
	CHECK(ra->text().isEmpty() && dec->text().isEmpty(), "and cleared by the next task");

	// the link of the step to the motion of the task
	editor.loadTask(comet, "C2025A1");
	IndigoSequence *steps = editor.findChild<IndigoSequence*>();
	IndigoSequenceItem *motion = nullptr;
	for (int i = 0; i < steps->itemCount() && !motion; i++) {
		if (steps->getItemAt(i)->getType() == SC_SET_OBJECT_MOTION) motion = steps->getItemAt(i);
	}
	CHECK(motion && motion->isTargetBound(), "the step follows the motion of the task");
	if (!motion) return;
	motion->setTargetBound(false);
	CHECK(motion->scriptParameters() == QStringList({ "0", "0", "\"h\"" }), "released it has its own rates: %s", u(motion->scriptParameters().join(",")).constData());
	motion->setTargetBound(true);
	CHECK(editor.taskText() == comet, "bound again it is as loaded");
	IndigoSequenceItem added(SC_SET_OBJECT_MOTION, steps);
	CHECK(added.scriptParameters() == QStringList({ TASK_MOTION_RA, TASK_MOTION_DEC, TASK_MOTION_UNIT }), "a new step of a task follows its motion: %s", u(added.scriptParameters().join(",")).constData());
	IndigoSequenceItem plain(SC_SET_OBJECT_MOTION);
	CHECK(plain.scriptParameters() == QStringList({ "0", "0", "\"h\"" }), "a step of a sequence has its own rates: %s", u(plain.scriptParameters().join(",")).constData());

	// the unit goes with the rates: a fixed one, as before scheduler_task.rate_unit, is not the motion of the task
	for (const char *unit_text : { "scheduler_task.dec_rate, \"s\"", "scheduler_task.dec_rate, \"h\"" }) {
		QString fixed_unit = QString(comet).replace("scheduler_task.dec_rate, scheduler_task.rate_unit", unit_text);
		editor.loadTask(fixed_unit, "C2025A1");
		CHECK(!editor.isVisualMode() && editor.taskText() == fixed_unit, "set_object_motion(scheduler_task.ra_rate, %s) is edited as text", unit_text);
	}
	QString task_unit = QString(comet).replace("45.2, -12.80001234, \"min\"", "45.2, -12.80001234, scheduler_task.rate_unit");
	editor.loadTask(task_unit, "C2025A1");
	CHECK(!editor.isVisualMode() && editor.taskText() == task_unit, "numbers with the unit of the task are edited as text");

	// one rate of the task and one number, or the rates swapped, can not be shown
	for (const char *rates : { "scheduler_task.ra_rate, 5", "5, scheduler_task.dec_rate", "scheduler_task.dec_rate, scheduler_task.ra_rate" }) {
		QString mixed = QString(comet).replace("scheduler_task.ra_rate, scheduler_task.dec_rate", rates);
		editor.loadTask(mixed, "C2025A1");
		CHECK(!editor.isVisualMode() && editor.taskText() == mixed, "set_object_motion(%s) is edited as text", rates);
	}
}

/* @orbit: the elements as the agent reads them, the field of the Scheduling page and its steps */
static void testOrbit() {
	const QString comet_line = "0012P         2024 04 21.2225  0.782051  0.954755  199.0392  255.8698   74.1364  20261221   5.0  6.0  12P/Pons-Brooks                                          MPEC 2026-TI5";
	SchedulerOrbit comet = SchedulerOrbit::parse(comet_line);
	CHECK(comet.kind == SchedulerOrbit::Comet && comet.designation == "0012P" && qAbs(comet.q - 0.782051) < 1e-9 && qAbs(comet.e - 0.954755) < 1e-9 && qAbs(comet.i - 74.1364) < 1e-9,
		"a line of CometEls.txt: %s", u(comet.summary()).constData());
	CHECK(SchedulerOrbit::dateText(comet.epoch) == "2026-12-21", "with its epoch: %s", u(SchedulerOrbit::dateText(comet.epoch)).constData());
	const QString eros_line = "00433   10.38  0.46 K2555 310.55432  178.92979  304.27011   10.82847  0.2228359  0.55974514   1.4579744  0 E2025-C67  9475 120 1893-2025 0.38 M-v 3Eh MPCLINUX   4000      (433) Eros              20250209";
	SchedulerOrbit eros = SchedulerOrbit::parse(eros_line);
	CHECK(eros.kind == SchedulerOrbit::Asteroid && eros.designation == "00433" && qAbs(eros.q - 1.4579744 * (1 - 0.2228359)) < 1e-9 && SchedulerOrbit::dateText(eros.epoch) == "2025-05-05",
		"a line of MPCORB.DAT, its packed epoch: %s", u(eros.summary()).constData());
	SchedulerOrbit perihelion = SchedulerOrbit::parse("q 0.7820 e 0.9548 i 74.136 node 255.870 peri 199.039 T 2024-04-21.2225");
	CHECK(perihelion.kind == SchedulerOrbit::Perihelion && perihelion.epoch == 0, "the elements by keyword from the perihelion, the epoch optional");
	SchedulerOrbit mean = SchedulerOrbit::parse("A 1.458 E 0.2228 I 10.83 NODE 304.27 PERI 178.93 M 310.55 EPOCH 2460800.5");
	CHECK(mean.kind == SchedulerOrbit::MeanAnomaly && mean.epoch == 2460800.5 && qAbs(mean.q - 1.458 * (1 - 0.2228)) < 1e-9, "from the mean anomaly, any case, a julian date");
	CHECK(qAbs(SchedulerOrbit::julianDate(2000, 1, 1.5) - 2451545.0) < 1e-9, "J2000 is JD 2451545.0");
	CHECK(comet.name == "12P/Pons-Brooks" && eros.name == "(433) Eros", "the names of the lines: '%s' '%s'", u(comet.name).constData(), u(eros.name).constData());
	CHECK(comet.summary().startsWith("comet 12P/Pons-Brooks: q 0.7821 AU") && eros.summary().startsWith("asteroid (433) Eros: q "), "the summary has the name: %s", u(comet.summary()).constData());
	CHECK(SchedulerOrbit::parse(comet_line.mid(0, 4) + comet_line.mid(4).trimmed().prepend(' ')).valid(), "a line with fewer blanks is read");

	// what is wrong is said, and what it should be
	const QList<QPair<QString, QString>> bad = {
		{ "q 0.78 e 0.95 i 74 node 255", "peri and T are missing, the perihelion form 'q e i node peri T [epoch]'" },
		{ "q 0.78 e 0.95", "i, node, peri, T are missing" },
		{ "q 0.78 e 0.95 i 74 node 255 peri 199 T 2024-04-21 M 3", "M is not an element of the perihelion form" },
		{ "a 1.4 e 1.2 i 10 node 300 peri 170 M 10 epoch 2460800.5", "e 1.2 is not an ellipse: the mean anomaly form needs e below 1, give q and T instead" },
		{ "a 1.4 e 0.2 i 10 node 300 peri 170 M 10", "epoch is missing, the mean anomaly form" },
		{ "q 0.78 e 0.95 i 190 node 255 peri 199 T 2024-04-21", "i '190' must be 0 to 180°" },
		{ "q 0.78 e 0.95 i 74 node 255 peri 199 T 2024-13-21", "T '2024-13-21' is not a date, YYYY-MM-DD.ddd TT or a julian date" },
		{ "q 1e-1 e 0.95 i 74 node 255 peri 199 T 2024-04-21", "q '1e-1' must be a distance in AU, a plain decimal number without an exponent" },
		{ "q 0 e 0.95 i 74 node 255 peri 199 T 2024-04-21", "the perihelion distance must be above 0 AU" },
		{ "q 0.78 e 0.95 x 74", "'x' is not an element, they are q a e i node peri T M epoch" },
		{ "q 0.78 e", "e has no value" },
		{ "q 0.78 e 0.9 e 0.9", "e is given twice" },
		{ "e 0.95 q 0.78 i 74 node 255 peri 199 T 2024-04-21", "the elements by keyword start with q" },
		{ "M31 Andromeda", "too short for a line of MPCORB.DAT or CometEls.txt" },
		{ "this is a sentence that is long but not any line of elements", "not a line of MPCORB.DAT, it has no packed epoch like K2555" },
		{ comet_line.left(62), "a line of CometEls.txt with the perihelion 2024 04 21.2225, but only 4 of the 5 elements after it" },
		{ QString(comet_line).replace("0.954755", "0.95x"), "but e '0.95x' is not a number" },
		{ eros_line.left(70), "a line of MPCORB.DAT with the epoch K2555, but only 4 of the 7 elements after it" },
		{ QString(eros_line).replace("0.2228359", "1.2228359"), "a line of MPCORB.DAT, but e 1.22284 must be 0 to below 1" },
		{ "", "no elements" }
	};
	for (const auto& one : bad) {
		SchedulerOrbit orbit = SchedulerOrbit::parse(one.first);
		CHECK(!orbit.valid() && orbit.error.contains(one.second), "'%s' is refused: %s", u(one.first.left(50)).constData(), u(orbit.error).constData());
	}

	// the elements by keyword written as the agent reads them
	CHECK(SchedulerOrbit::dateText(2451545.0, 2) == "2000-01-01.50" && SchedulerOrbit::dateText(2460421.722081712, 6) == "2024-04-21.222082", "a date with its fraction: %s", u(SchedulerOrbit::dateText(2460421.722081712, 6)).constData());
	CHECK(SchedulerOrbit::dateText(2451545.4999999, 3) == "2000-01-02.000", "rounded up to the next day: %s", u(SchedulerOrbit::dateText(2451545.4999999, 3)).constData());
	QString written = SchedulerOrbit::perihelionText(0.78209999200694, 0.95479690261862, 74.135877120803, 255.86969271562, 199.04276854926, 2460421.722081712, 2461397.5);
	CHECK(written == "q 0.782099992 e 0.954796903 i 74.135877 node 255.869693 peri 199.042769 T 2024-04-21.222082 epoch 2026-12-23.0", "the perihelion form: %s", u(written).constData());
	CHECK(SchedulerOrbit::parse(written).kind == SchedulerOrbit::Perihelion && qAbs(SchedulerOrbit::parse(written).epoch - 2461397.5) < 1e-9, "is read back");
	written = SchedulerOrbit::meanAnomalyText(1.4582898389320, 0.22284167981071, 10.828588209899, 304.26784759248, 178.93005500109, 172.75876478526, 2461397.5);
	CHECK(written == "a 1.458289839 e 0.22284168 i 10.828588 node 304.267848 peri 178.930055 M 172.758765 epoch 2026-12-23.0", "the mean anomaly form: %s", u(written).constData());
	CHECK(SchedulerOrbit::parse(written).kind == SchedulerOrbit::MeanAnomaly, "is read back");

	// the element files of the Minor Planet Center: the name or the designation, not the numbers
	QTemporaryDir dir;
	QString path = dir.filePath("CometEls.txt");
	QFile file(path);
	if (file.open(QIODevice::WriteOnly)) {
		file.write("Header line of the file 2026\n");
		file.write(comet_line.toLatin1() + "  \r\n");
		file.write(eros_line.toLatin1() + "\n");
		file.close();
	}
	QList<SchedulerOrbitFound> found = SchedulerOrbitSearch::searchFile(path, "pons");
	CHECK(found.size() == 1 && found[0].name == "12P/Pons-Brooks" && found[0].elements == comet_line && found[0].source == "CometEls.txt", "a comet is found by its name in a file: %d", int(found.size()));
	found = SchedulerOrbitSearch::searchFile(path, "433");
	CHECK(found.size() == 1 && found[0].name == "(433) Eros" && found[0].elements == eros_line, "an asteroid by its number: %d", int(found.size()));
	CHECK(SchedulerOrbitSearch::searchFile(path, "0012p").size() == 1, "and by the designation of the line, any case");
	CHECK(SchedulerOrbitSearch::searchFile(path, "2026").isEmpty() && SchedulerOrbitSearch::searchFile(path, "Header").isEmpty(), "not by the numbers or other lines");
	SchedulerOrbitSearch::setFilesConfig(dir.filePath("orbit_files"));
	SchedulerOrbitSearch::setFiles({ path });
	QFile kept(dir.filePath("orbit_files"));
	CHECK(kept.open(QIODevice::ReadOnly) && kept.readAll() == (path + "\n").toUtf8(), "the files are kept");
	SchedulerOrbitSearch::setFiles({});
	CHECK(!QFile::exists(dir.filePath("orbit_files")) && SchedulerOrbitSearch::files().isEmpty(), "and forgotten");

	// the answers of JPL
	QString message, spkid;
	bool is_comet;
	const QByteArray sbdb_comet = R"js({"object":{"des":"12P","spkid":"1000068","prefix":"P","fullname":"12P/Pons-Brooks","kind":"cn"},"orbit":{"epoch":"2460211.5","elements":[{"name":"e","value":".954561244241766"},{"name":"a","value":"17.18491452391846"},{"name":"q","value":".7808611337784586"},{"name":"i","value":"74.19091025149504"},{"name":"om","value":"255.8553515784109"},{"name":"w","value":"198.9879991135792"},{"name":"ma","value":"357.0928096847352"},{"name":"tp","value":"2460421.631157980603"},{"name":"per","value":null}]}})js";
	found = SchedulerOrbitSearch::fromSbdb(sbdb_comet, &message, &spkid, &is_comet);
	CHECK(found.size() == 1 && found[0].name == "12P/Pons-Brooks" && is_comet && spkid == "1000068" && message.isEmpty(), "a comet of the Small-Body Database");
	CHECK(!found.isEmpty() && found[0].elements == "q 0.780861134 e 0.954561244 i 74.19091 node 255.855352 peri 198.987999 T 2024-04-21.131158 epoch 2023-09-24.0", "in the perihelion form: %s", found.isEmpty() ? "" : u(found[0].elements).constData());
	const QByteArray sbdb_asteroid = R"js({"object":{"spkid":"20000433","shortname":"433 Eros","fullname":"433 Eros (A898 PA)","kind":"an","des":"433"},"orbit":{"epoch":"2461200.5","elements":[{"name":"e","value":".2228"},{"name":"a","value":"1.458"},{"name":"q","value":"1.133"},{"name":"i","value":"10.83"},{"name":"om","value":"304.27"},{"name":"w","value":"178.93"},{"name":"ma","value":"62.5"},{"name":"tp","value":"2461088.813"}]}})js";
	found = SchedulerOrbitSearch::fromSbdb(sbdb_asteroid, &message, &spkid, &is_comet);
	CHECK(found.size() == 1 && found[0].name == "433 Eros" && !is_comet && found[0].elements == "a 1.458 e 0.2228 i 10.83 node 304.27 peri 178.93 M 62.5 epoch 2026-06-09.0", "an asteroid in the mean anomaly form: %s", found.isEmpty() ? "" : u(found[0].elements).constData());
	found = SchedulerOrbitSearch::fromSbdb(R"js({"list":[{"name":"7645 Pons (1989 AC2)","pdes":"7645"},{"name":"C/1801 N1 (Pons)","pdes":"1801 N1"}],"count":2,"code":"300"})js", &message, &spkid, &is_comet);
	CHECK(found.size() == 2 && found[1].name == "C/1801 N1 (Pons)" && found[1].lookup == "1801 N1" && found[1].elements.isEmpty(), "the objects a name matches, to be looked up");
	found = SchedulerOrbitSearch::fromSbdb(R"js({"code":"200","message":"specified object was not found"})js", &message, &spkid, &is_comet);
	CHECK(found.isEmpty() && message == "specified object was not found", "or why there is none: %s", u(message).constData());
	const QByteArray horizons = QJsonDocument(QJsonObject({ { "result",
		"Target body name: 12P/Pons-Brooks\n"
		"            JDTDB,            Calendar Date (TDB),                     EC,                     QR,                     IN,                     OM,                      W,                     Tp,                      N,                     MA,                     TA,                      A,                     AD,                     PR,\n"
		"**************\n"
		"$$SOE\n"
		"2461397.500000000, A.D. 2026-Dec-23 00:00:00.0000,  9.547969026186176E-01,  7.820999920069439E-01,  7.413587712080331E+01,  2.558696927156162E+02,  1.990427685492639E+02,  2.460421722081712E+06,  1.369502858880129E-02,  1.336330648726859E+01,  1.512636487286349E+02,  1.730191153513882E+01,  3.382172307827070E+01,  2.628691117113690E+04,\n"
		"$$EOE\n" } })).toJson();
	CHECK(SchedulerOrbitSearch::fromHorizons(horizons, true) == "q 0.782099992 e 0.954796903 i 74.135877 node 255.869693 peri 199.042769 T 2024-04-21.222082 epoch 2026-12-23.0", "the osculating elements of Horizons: %s", u(SchedulerOrbitSearch::fromHorizons(horizons, true)).constData());
	CHECK(SchedulerOrbitSearch::fromHorizons(horizons, false).startsWith("a 17.301911535 e 0.954796903"), "an asteroid in the mean anomaly form: %s", u(SchedulerOrbitSearch::fromHorizons(horizons, false)).constData());
	CHECK(SchedulerOrbitSearch::fromHorizons(R"js({"result":"No matches found."})js", true).isEmpty(), "and none without the data");

	// the task of the guide is shown with its steps, and written back unchanged
	const QString task =
		"// @task     12P/Pons-Brooks\n"
		"// @orbit    " + comet_line + "\n"
		"// @altitude > 30\n"
		"// @duration 45\n\n"
		"var sequence = new Sequence(scheduler_task.name);\n"
		"sequence.unpark();\n"
		"sequence.enable_tracking();\n"
		"sequence.slew(scheduler_task.ra, scheduler_task.dec);\n"
		"sequence.set_track_rate(\"SIDEREAL\");\n"
		"sequence.set_object_motion(scheduler_task.ra_rate, scheduler_task.dec_rate, scheduler_task.rate_unit);\n"
		"sequence.capture_batch(30, 60);\n"
		"sequence.reset_track_rate_offset();\n"
		"sequence.start();\n";
	SchedulerTaskEditor editor;
	editor.loadTask(task, "12P/Pons-Brooks");
	CHECK(editor.isVisualMode(), "a task with @orbit is shown with the steps");
	CHECK(editor.taskText() == task, "and written back unchanged, the blanks of the line kept:\n%s", u(editor.taskText()).constData());
	SchedulerTaskForm *form = editor.findChild<SchedulerTaskForm*>();
	QLineEdit *elements = form->findChild<QLineEdit*>("TaskField_orbit_0");
	QLabel *info = form->findChild<QLabel*>("TaskField_orbit_info");
	CHECK(elements && info && checkBox(form, "Orbit")->isChecked() && form->hasOrbit() && form->hasPosition() && form->hasRates(), "the orbit is checked");
	if (!elements || !info) return;
	CHECK(!info->isHidden() && info->text().startsWith("comet 12P/Pons-Brooks: q 0.7821 AU, e 0.9548, i 74.1°, epoch 2026-12-21"), "what it is is shown: %s", u(info->text()).constData());
	CHECK(form->findChild<QToolButton*>("TaskField_orbit_edit"), "with the button of the elements editor");
	// SCHEDULER_ORBIT_STALE_DAYS
	double days = SchedulerOrbit::julianDateOf(QDateTime::currentSecsSinceEpoch()) - comet.epoch;
	CHECK(comet.epochWarning(comet.epoch + 200) == "Orbital elements are 200 days old, the target may be off position.", "elements of long ago: %s", u(comet.epochWarning(comet.epoch + 200)).constData());
	CHECK(comet.epochWarning(comet.epoch - 200) == "Orbital elements are for a date 200 days from now, the target may be off position.", "elements of a date far ahead: %s", u(comet.epochWarning(comet.epoch - 200)).constData());
	CHECK(comet.epochWarning(comet.epoch + 119).isEmpty() && comet.epochWarning(comet.epoch - 119).isEmpty(), "no warning near the epoch");
	CHECK(info->text().contains("the target may be off position.") == (qAbs(days) > 120), "old elements are pointed out: %s", u(info->text()).constData());
	CHECK(info->styleSheet() == (qAbs(days) > 120 ? QString("color: %1;").arg(STATE_BUSY_TEXT.name()) : QString()), "in the color of a warning of the theme: %s", u(info->styleSheet()).constData());
	elements->setText("q 0.78 e 0.95");
	CHECK(info->text() == "Invalid orbital elements: i, node, peri, T are missing, the perihelion form 'q e i node peri T [epoch]'", "elements that are not an orbit say why: %s", u(info->text()).constData());
	CHECK(info->styleSheet() == QString("color: %1;").arg(STATE_ALERT_TEXT.name()), "in the color of an alert of the theme: %s", u(info->styleSheet()).constData());
	// the note wraps at the right edge of the elements, also in a wide editor, and is as high as its lines:
	// the row of the form is not asked again for the height at that width, none of them is cut
	editor.resize(1400, 700);
	editor.show();
	QTabWidget *pages = editor.findChild<QTabWidget*>("SchedulerEditorPages");
	for (int i = 0; pages && i < pages->count(); i++) if (pages->tabText(i) == "Scheduling") pages->setCurrentIndex(i);
	for (int i = 0; i < 5; i++) QApplication::processEvents();
	int one_line = info->fontMetrics().lineSpacing();
	CHECK(info->isVisible() && info->height() >= info->heightForWidth(info->width()) && info->height() >= 2 * one_line && info->parentWidget()->height() >= info->height(),
		"the wrapped note has the height of its lines: %d for %d px wide, needs %d, its row %d", info->height(), info->width(), info->heightForWidth(info->width()), info->parentWidget()->height());
	elements->setText(comet_line);
	for (int i = 0; i < 5; i++) QApplication::processEvents();
	CHECK(info->height() == info->heightForWidth(info->width()), "and follows a shorter note: %d, needs %d", info->height(), info->heightForWidth(info->width()));
	editor.hide();
	elements->setText(comet_line);

	// exclusive with the target and the motion
	checkBox(form, "Target")->click();
	CHECK(checkBox(form, "Target")->isChecked() && !checkBox(form, "Orbit")->isChecked() && info->isHidden(), "the target unchecks the orbit");
	checkBox(form, "Orbit")->click();
	CHECK(!checkBox(form, "Target")->isChecked() && !checkBox(form, "Motion")->isChecked() && checkBox(form, "Orbit")->isChecked(), "the orbit unchecks the target");
	checkBox(form, "Motion")->click();
	CHECK(!checkBox(form, "Orbit")->isChecked(), "and the motion unchecks the orbit");

	// the target by its coordinates or by its orbit, the rows of the other are hidden
	QComboBox *kind = form->findChild<QComboBox*>("TaskField_position_kind");
	CHECK(kind && kind->currentText() == "coordinates" && !checkBox(form, "Target")->isHidden() && !checkBox(form, "Motion")->isHidden() && checkBox(form, "Orbit")->isHidden() && elements->parentWidget()->isHidden(),
		"checked coordinates show the target and the motion, not the orbit");
	if (!kind) return;
	kind->activated(1);
	kind->setCurrentIndex(1);
	CHECK(checkBox(form, "Orbit")->isChecked() && !checkBox(form, "Target")->isChecked() && !checkBox(form, "Motion")->isChecked() && checkBox(form, "Target")->isHidden()
		&& !checkBox(form, "Orbit")->isHidden() && !elements->parentWidget()->isHidden() && elements->text() == comet_line && !info->isHidden(), "the orbital elements check the orbit with its elements");
	kind->setCurrentIndex(0);
	kind->activated(0);
	CHECK(checkBox(form, "Target")->isChecked() && !checkBox(form, "Orbit")->isChecked() && !checkBox(form, "Target")->isHidden() && checkBox(form, "Orbit")->isHidden(), "the coordinates check the target");
	checkBox(form, "Target")->click();
	kind->setCurrentIndex(1);
	kind->activated(1);
	CHECK(!checkBox(form, "Orbit")->isChecked() && !checkBox(form, "Orbit")->isHidden() && kind->currentIndex() == 1, "without a position the kind is only chosen");
	editor.loadTask("// @task Flat\n\nvar sequence = new Sequence(scheduler_task.name);\nsequence.start();\n", "Flat");
	CHECK(kind->currentIndex() == 0 && !checkBox(form, "Target")->isHidden() && checkBox(form, "Orbit")->isHidden(), "the choice is not kept, a task without a position is shown by its coordinates");
	CHECK(!editor.taskText().contains("coordinates") && !editor.taskText().contains("orbital"), "and the choice is not written:\n%s", u(editor.taskText()).constData());
	checkBox(form, "Orbit")->click();
	editor.loadTask("// @task M31\n// @target 00:42:44.3 +41:16:09\n\nvar sequence = new Sequence(scheduler_task.name);\nsequence.start();\n", "M31");
	CHECK(kind->currentIndex() == 0 && checkBox(form, "Orbit")->isHidden(), "a task with a target is shown by its coordinates");
	editor.loadTask(task, "12P/Pons-Brooks");
	CHECK(kind->currentIndex() == 1 && checkBox(form, "Target")->isHidden() && !checkBox(form, "Orbit")->isHidden(), "and one with an orbit by its orbit");
	checkBox(form, "Motion")->click();
	CHECK(kind->currentIndex() == 0 && !checkBox(form, "Orbit")->isChecked(), "the motion checked shows the coordinates");
	QString error;
	SchedulerTaskForm plain;
	CHECK(!plain.setHeader({ { "task", "A" }, { "target", "1 2" }, { "orbit", comet_line } }, &error) && error == "@orbit and @target are exclusive", "a header with both is refused: %s", u(error).constData());
	CHECK(!plain.setHeader({ { "task", "A" }, { "orbit", comet_line }, { "motion", "1 2 arcsec/h" } }, &error) && error.contains("@orbit and @motion are exclusive"), "also with the motion: %s", u(error).constData());

	// a new orbit task gets the goto and the motion, unchecked the motion goes
	editor.loadTask("// @task NEO\n\nvar sequence = new Sequence(scheduler_task.name);\nsequence.capture_batch(10, 30);\nsequence.start();\n", "NEO");
	checkBox(form, "Orbit")->click();
	QTest::keyClicks(elements, "a 1.458 e 0.2228 i 10.83 node 304.27 peri 178.93 M 310.55 epoch 2460800.5");
	QTest::keyClick(elements, Qt::Key_Return);
	QString body = SchedulerTask::fromText(editor.taskText()).body();
	CHECK(body.contains("sequence.slew(scheduler_task.ra, scheduler_task.dec);\nsequence.set_object_motion(scheduler_task.ra_rate, scheduler_task.dec_rate, scheduler_task.rate_unit);\nsequence.capture_batch"),
		"the orbit adds the goto and the motion:\n%s", u(editor.taskText()).constData());
	CHECK(SchedulerTask::fromText(editor.taskText()).value("orbit") == "a 1.458 e 0.2228 i 10.83 node 304.27 peri 178.93 M 310.55 epoch 2460800.5", "the elements are written as typed");
	QCheckBox *precise = form->findChild<QCheckBox*>("TaskField_orbit_2");
	CHECK(precise && precise->isEnabled(), "the goto of the orbit can be precise");
	if (precise) precise->click();
	CHECK(SchedulerTask::fromText(editor.taskText()).body().contains("sequence.precise_goto(1, scheduler_task.ra, scheduler_task.dec);"), "and is then a precise goto:\n%s", u(editor.taskText()).constData());
	checkBox(form, "Orbit")->click();
	body = SchedulerTask::fromText(editor.taskText()).body();
	CHECK(!body.contains("set_object_motion") && !body.contains("precise_goto"), "unchecked the motion and the goto are removed:\n%s", u(editor.taskText()).constData());
}

/* the editor of the orbital elements: a field for each, the two forms, no paste line */
static void testOrbitEditor() {
	const QString comet_line = "0012P         2024 04 21.2225  0.782051  0.954755  199.0392  255.8698   74.1364  20261221   5.0  6.0  12P/Pons-Brooks                                          MPEC 2026-TI5";
	const QString eros_line = "00433   10.38  0.46 K2555 310.55432  178.92979  304.27011   10.82847  0.2228359  0.55974514   1.4579744  0 E2025-C67  9475 120 1893-2025 0.38 M-v 3Eh MPCLINUX   4000      (433) Eros              20250209";
	SchedulerOrbitEditor editor;
	QComboBox *form = editor.findChild<QComboBox*>("SchedulerOrbitEditor_form");
	auto number = [&editor](const char *key) { return editor.findChild<QDoubleSpinBox*>(QString("SchedulerOrbitEditor_") + key); };
	QDateTimeEdit *tp = editor.findChild<QDateTimeEdit*>("SchedulerOrbitEditor_T");
	QDateTimeEdit *epoch = editor.findChild<QDateTimeEdit*>("SchedulerOrbitEditor_epoch");
	QCheckBox *has_epoch = editor.findChild<QCheckBox*>("SchedulerOrbitEditor_has_epoch");
	QLineEdit *value = editor.findChild<QLineEdit*>("SchedulerOrbitEditor_value");
	QLabel *status = editor.findChild<QLabel*>("SchedulerOrbitEditor_status");
	QPushButton *ok = editor.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
	CHECK(form && tp && epoch && has_epoch && value && status && ok && number("q") && number("a") && number("e") && number("i") && number("node") && number("peri") && number("M"), "a field for each element");
	if (!form || !tp || !epoch || !has_epoch || !value || !status || !ok) return;

	// a new orbit: nothing to take yet
	CHECK(editor.value().isEmpty() && !ok->isEnabled() && status->text().startsWith("Type the elements"), "a new orbit says what to do: %s", u(status->text()).constData());
	number("q")->setValue(0.5);
	number("e")->setValue(0.9);
	number("i")->setValue(10);
	CHECK(editor.value().startsWith("q 0.5 e 0.9 i 10 node 0 peri 0 T ") && !editor.value().contains("epoch") && ok->isEnabled(), "typed elements are the perihelion form, without an epoch: %s", u(editor.value()).constData());
	number("q")->setValue(0);
	CHECK(!ok->isEnabled() && status->text() == "Invalid orbital elements: the perihelion distance must be above 0 AU" && status->styleSheet() == QString("color: %1;").arg(STATE_ALERT_TEXT.name()), "what the agent refuses is said: %s", u(status->text()).constData());

	// a line of CometEls.txt fills the perihelion form and stays as it is
	editor.setValue(comet_line);
	CHECK(form->currentIndex() == 0 && qAbs(number("q")->value() - 0.782051) < 1e-9 && qAbs(number("e")->value() - 0.954755) < 1e-9 && qAbs(number("i")->value() - 74.1364) < 1e-9
		&& qAbs(number("node")->value() - 255.8698) < 1e-9 && qAbs(number("peri")->value() - 199.0392) < 1e-9, "a comet line fills the fields");
	CHECK(tp->dateTime() == QDateTime(QDate(2024, 4, 21), QTime(5, 20, 24), Qt::UTC) && has_epoch->isChecked() && epoch->dateTime().date() == QDate(2026, 12, 21), "with the dates: %s", u(tp->dateTime().toString(Qt::ISODate)).constData());
	CHECK(!number("a")->isVisible() || number("a")->isHidden(), "the semi-major axis is not of the form");
	CHECK(editor.value() == comet_line && ok->isEnabled(), "unchanged it is the line");
	number("e")->setValue(0.95);
	CHECK(editor.value() == "q 0.782051 e 0.95 i 74.1364 node 255.8698 peri 199.0392 T 2024-04-21.222500 epoch 2026-12-21.0", "changed it is the elements by keyword: %s", u(editor.value()).constData());

	// the other form converts the elements, and back
	double t = SchedulerOrbitEditor::julianDate(tp->dateTime());
	form->setCurrentIndex(1);
	SchedulerOrbit mean = SchedulerOrbit::parse(editor.value());
	CHECK(mean.kind == SchedulerOrbit::MeanAnomaly && qAbs(mean.a - 0.782051 / 0.05) < 1e-6 && has_epoch->isChecked() && !has_epoch->isEnabled(), "the mean anomaly form: %s", u(editor.value()).constData());
	form->setCurrentIndex(0);
	CHECK(qAbs(number("q")->value() - 0.782051) < 1e-8 && qAbs(SchedulerOrbitEditor::julianDate(tp->dateTime()) - t) < 1e-3, "and back the same perihelion: %s", u(editor.value()).constData());

	// a line of MPCORB.DAT is the mean anomaly form
	editor.setValue(eros_line);
	CHECK(form->currentIndex() == 1 && qAbs(number("a")->value() - 1.4579744) < 1e-9 && qAbs(number("M")->value() - 310.55432) < 1e-9 && editor.value() == eros_line, "an asteroid line fills the mean anomaly form");

	// an open orbit has only the perihelion form
	editor.setValue("q 0.39 e 1.0002 i 139 node 21.7 peri 308.6 T 2024-09-27.86");
	form->setCurrentIndex(1);
	CHECK(form->currentIndex() == 0 && status->text().contains("open orbit"), "an open orbit keeps its form: %s", u(status->text()).constData());

	// the text is pasted in the Orbit field of the task, the editor has no paste line
	CHECK(!editor.findChild<QLineEdit*>("SchedulerOrbitEditor_paste") && value->isReadOnly(), "no paste line in the editor, the value is read only");
	QPushButton *lookup = editor.findChild<QPushButton*>("SchedulerOrbitEditor_lookup");
	CHECK(lookup && lookup->text() == "Find..." && !lookup->icon().isNull() && !editor.findChild<QDialogButtonBox*>()->buttons().contains(lookup), "the elements are found with the Find... button on top");

	// elements the agent would refuse are shown with why
	editor.setValue("q 0.78 e 0.95");
	CHECK(!ok->isEnabled() && status->text().contains("are missing") && value->text() == "q 0.78 e 0.95" && editor.value() == "q 0.78 e 0.95", "refused elements are the value with why: %s", u(status->text()).constData());
}

/* the motion of the Scheduling page and its step */
static void testMotionStep() {
	const QString step = "sequence.set_object_motion(scheduler_task.ra_rate, scheduler_task.dec_rate, scheduler_task.rate_unit);\n";
	const QString head = "// @task A\n// @target 10:00:00.00 +20:00:00.00\n\nvar sequence = new Sequence(scheduler_task.name);\n";
	SchedulerTaskEditor editor;
	SchedulerTaskForm *form = editor.findChild<SchedulerTaskForm*>();
	QCheckBox *motion = form->findChild<QCheckBox*>("TaskField_motion");
	QDoubleSpinBox *rate = form->findChild<QDoubleSpinBox*>("TaskField_motion_0");
	CHECK(motion && rate, "the form has the motion");
	if (!motion || !rate) return;
	auto body = [&editor]() { return SchedulerTask::fromText(editor.taskText()).body(); };

	// after the goto and the track rate, once, and removed with the motion
	const QString plain = head + "sequence.slew(scheduler_task.ra, scheduler_task.dec);\nsequence.set_track_rate(\"SIDEREAL\");\nsequence.capture_batch(2, 10);\nsequence.start();\n";
	editor.loadTask(plain, "A");
	const QString before = body();
	motion->click();
	CHECK(body().contains("sequence.set_track_rate(\"SIDEREAL\");\n" + step + "sequence.capture_batch(2, 10);"), "the motion is applied after the goto and the track rate:\n%s", u(body()).constData());
	rate->setValue(45.2);
	CHECK(body().count("set_object_motion") == 1, "an edited rate adds no other step:\n%s", u(body()).constData());
	motion->click();
	CHECK(body() == before, "unchecked the step is removed:\n%s", u(body()).constData());

	// in the repeat of the goto, the comment of a removed step is kept
	editor.loadTask(head + "sequence.repeat(2, function() {\n\tsequence.slew(scheduler_task.ra, scheduler_task.dec);\n\tsequence.capture_batch(2, 10);\n});\nsequence.start();\n", "A");
	motion->click();
	CHECK(body().contains("scheduler_task.dec);\n\t" + step + "\tsequence.capture_batch"), "the step is in the repeat of the goto:\n%s", u(body()).constData());
	QString commented = editor.taskText().replace("\t" + step, "\t// comet\n\t" + step);
	editor.loadTask(commented, "A");
	CHECK(editor.isVisualMode() && editor.taskText() == commented, "loading does not change the steps");
	motion->click();
	CHECK(!body().contains("set_object_motion") && body().contains("\t// comet\n\tsequence.capture_batch"), "the comment stays:\n%s", u(body()).constData());

	// a step with its own rates follows the motion that is set, and is kept without it
	const QString own = head + "sequence.slew(scheduler_task.ra, scheduler_task.dec);\nsequence.set_object_motion(1, 2, \"h\");\nsequence.start();\n";
	editor.loadTask(own, "A");
	motion->click();
	CHECK(body().contains(step) && body().count("set_object_motion") == 1, "the step follows the motion:\n%s", u(body()).constData());
	editor.loadTask(QString(own).replace("\n\nvar", "\n// @motion 1 2 arcsec/h\n\nvar"), "A");
	checkBox(form, "precise")->click();
	CHECK(body().contains("set_object_motion(1, 2, \"h\")"), "a change of the goto keeps the rates of the step:\n%s", u(body()).constData());
	motion->click();
	CHECK(body().contains("set_object_motion(1, 2, \"h\")"), "a step with its own rates is not removed:\n%s", u(body()).constData());

	// without a goto both are added; a motion set before the target waits for it
	editor.loadTask(head + "sequence.capture_batch(2, 10);\nsequence.start();\n", "A");
	motion->click();
	CHECK(body().contains("sequence.slew(scheduler_task.ra, scheduler_task.dec);\n" + step + "sequence.capture_batch"), "the goto is added with the motion:\n%s", u(body()).constData());
	editor.loadTask(QString(plain).remove("// @target 10:00:00.00 +20:00:00.00\n"), "A");
	motion->click();
	CHECK(checkBox(form, "Target")->isChecked(), "the motion checks the target it needs");
	CHECK(!body().contains("set_object_motion"), "no step before the target is set");
	CHECK(!SchedulerTask::fromText(editor.taskText()).has("target"), "a target without coordinates is not written");
	for (QLineEditSG *edit : form->findChildren<QLineEditSG*>()) {
		edit->setText(edit->sgMode() == QLineEditSG::RA ? "10:00:00" : "+20:00:00");
		emit edit->textEdited(edit->text());
		emit edit->editingFinished();
	}
	CHECK(body().count(step) == 1, "the step is added with the target:\n%s", u(body()).constData());

	// after a precise goto and the tracking, only the steps right after the goto are passed
	const QString precise = "sequence.precise_goto(3, scheduler_task.ra, scheduler_task.dec);\n";
	editor.loadTask(head + precise + "sequence.enable_tracking();\nsequence.set_track_rate(\"SIDEREAL\");\nsequence.wait(1);\nsequence.enable_tracking();\nsequence.start();\n", "A");
	motion->click();
	CHECK(body().contains(precise + "sequence.enable_tracking();\nsequence.set_track_rate(\"SIDEREAL\");\n" + step + "sequence.wait(1);\nsequence.enable_tracking();"),
		"the step is after the precise goto and the tracking:\n%s", u(body()).constData());

	// a disabled goto or motion does not count and is kept
	const QString slew = "sequence.slew(scheduler_task.ra, scheduler_task.dec);\n";
	editor.loadTask(head + "//* " + slew + "sequence.wait(1);\n" + slew + "sequence.capture_batch(2, 10);\nsequence.start();\n", "A");
	CHECK(editor.isVisualMode(), "a disabled goto is shown with the steps");
	motion->click();
	CHECK(body().contains("//* " + slew + "sequence.wait(1);\n" + slew + step + "sequence.capture_batch"), "the step is after the goto that runs:\n%s", u(body()).constData());
	const QString disabled = "//* sequence.set_object_motion(1, 2, \"h\");\n";
	editor.loadTask(head + slew + disabled + "sequence.start();\n", "A");
	motion->click();
	CHECK(body().contains(slew + step + disabled), "a disabled motion is kept and the step added:\n%s", u(body()).constData());

	// only the first of several steps follows the motion
	editor.loadTask(head + slew + "sequence.set_object_motion(1, 2, \"h\");\nsequence.wait(1);\nsequence.set_object_motion(3, 4, \"min\");\nsequence.start();\n", "A");
	motion->click();
	CHECK(body().contains(slew + step + "sequence.wait(1);\nsequence.set_object_motion(3, 4, \"min\");"), "the second step keeps its rates:\n%s", u(body()).constData());

	// opened without the step nothing is added, until the motion is edited, the unit alone as well
	const QString no_step = QString(plain).replace("\n\nvar", "\n// @motion 1 2 arcsec/h\n\nvar");
	editor.loadTask(no_step, "A");
	CHECK(editor.isVisualMode() && body() == before, "loading adds no step:\n%s", u(editor.taskText()).constData());
	QComboBox *unit = form->findChild<QComboBox*>("TaskField_motion_3");
	CHECK(unit, "the motion has a unit");
	if (!unit) return;
	unit->setCurrentText("arcsec/min");
	CHECK(SchedulerTask::fromText(editor.taskText()).value("motion") == "1 2 arcsec/min" && body().count(step) == 1, "the step is added with the unit:\n%s", u(editor.taskText()).constData());
	unit->setCurrentText("arcsec/s");
	CHECK(body().count("set_object_motion") == 1, "another unit adds no other step:\n%s", u(body()).constData());

	// the comment of a removed step that is the last one, of a repeat and of the sequence
	for (const QString& block : { "sequence.repeat(2, function() {\n\t" + slew + "\t// comet\n\t" + step + "});\n", slew + "// comet\n" + step }) {
		const QString last = QString(head).replace("\n\nvar", "\n// @motion 1 2 arcsec/h\n\nvar") + block + "sequence.start();\n";
		editor.loadTask(last, "A");
		CHECK(editor.isVisualMode() && body() == SchedulerTask::fromText(last).body(), "a commented last step is shown:\n%s", u(editor.taskText()).constData());
		motion->click();
		const QString expected = QString(SchedulerTask::fromText(last).body()).remove(QRegularExpression("\t?sequence\\.set_object_motion[^\n]*\n"));
		CHECK(body() == expected, "the comment of the last step stays:\n%s", u(editor.taskText()).constData());
		const QString text = editor.taskText();
		editor.loadTask(text, "A");
		CHECK(editor.isVisualMode() && editor.taskText() == text, "and is read back with the steps");
	}
}

/* the header and the steps agree after every switch of the target, the motion and the orbit */
static void testTargetSwitching() {
	const QString slew = "sequence.slew(scheduler_task.ra, scheduler_task.dec);\n";
	const QString precise_goto = "sequence.precise_goto(5, scheduler_task.ra, scheduler_task.dec);\n";
	const QString step = "sequence.set_object_motion(scheduler_task.ra_rate, scheduler_task.dec_rate, scheduler_task.rate_unit);\n";
	const QString head = "// @task A\n// @target 10:00:00.00 +20:00:00.00\n// @motion 1 2 arcsec/h\n\nvar sequence = new Sequence(scheduler_task.name);\n";
	const QString text = head + "sequence.wait(1);\n" + precise_goto + step + "sequence.capture_batch(2, 10);\nsequence.start();\n";
	SchedulerTaskEditor editor;
	SchedulerTaskForm *form = editor.findChild<SchedulerTaskForm*>();
	QCheckBox *target = checkBox(form, "Target"), *motion = checkBox(form, "Motion"), *orbit = checkBox(form, "Orbit");
	QTabWidget *pages = editor.findChild<QTabWidget*>("SchedulerEditorPages");
	QLineEdit *elements = form->findChild<QLineEdit*>("TaskField_orbit_0");
	auto body = [&editor]() { return SchedulerTask::fromText(editor.taskText()).body(); };
	auto agree = [&](const QString& when) {
		SchedulerTask task = SchedulerTask::fromText(editor.taskText());
		bool position = task.has("target") || task.has("orbit");
		bool rates = task.has("orbit") || (task.has("target") && task.has("motion"));
		CHECK(task.body().contains("(scheduler_task.ra,") == false || position, "%s: a goto without a target:\n%s", u(when).constData(), u(editor.taskText()).constData());
		CHECK((task.body().count("scheduler_task.dec);") == 1) == position, "%s: the goto is there with the target:\n%s", u(when).constData(), u(editor.taskText()).constData());
		CHECK((task.body().count("set_object_motion") == 1) == rates, "%s: the motion step is there with the motion:\n%s", u(when).constData(), u(editor.taskText()).constData());
	};

	// off and on again, the goto is back at its place and of its kind, also after a look at the steps
	editor.loadTask(text, "A");
	target->click();
	CHECK(!motion->isChecked() && body().contains("sequence.wait(1);\nsequence.capture_batch"), "without the target its goto and the motion go:\n%s", u(editor.taskText()).constData());
	agree("target off");
	pages->setCurrentIndex(1);
	pages->setCurrentIndex(0);
	target->click();
	CHECK(body().contains("sequence.wait(1);\n" + precise_goto + "sequence.capture_batch"), "the goto is back at its place:\n%s", u(editor.taskText()).constData());
	agree("target on");
	motion->click();
	CHECK(editor.taskText().contains("sequence.wait(1);\n" + precise_goto + step), "and the motion after it:\n%s", u(editor.taskText()).constData());
	target->click();
	motion->click();
	CHECK(target->isChecked(), "the motion checks the target");
	CHECK(body() == SchedulerTask::fromText(text).body(), "the motion brings both back:\n%s", u(editor.taskText()).constData());

	// a goto to other coordinates and a disabled one are kept
	editor.loadTask(head + "//* " + slew + slew + "sequence.slew(1, 2);\nsequence.start();\n", "A");
	target->click();
	CHECK(body().contains("//* " + slew + "sequence.slew(1, 2);"), "only the gotos to the target that run are removed:\n%s", u(body()).constData());

	// the only step of a repeat
	editor.loadTask(head + "sequence.repeat(2, function() {\n\t" + slew + "});\nsequence.start();\n", "A");
	const QString repeated = body();
	target->click();
	const QString emptied = editor.taskText();
	target->click();
	CHECK(body() == repeated, "the goto is back in its repeat:\n%s", u(body()).constData());
	editor.loadTask(emptied, "A");
	CHECK(editor.isVisualMode(), "the repeat left without steps is shown:\n%s", u(emptied).constData());

	// a new task: the target waits for its coordinates, also after a look at the text and the steps
	editor.newTask();
	pages->setCurrentIndex(0);
	const QString empty = editor.taskText();
	motion->click();
	checkBox(form, "precise")->click();
	CHECK(target->isChecked() && editor.taskText() == empty, "neither key is written without the coordinates:\n%s", u(editor.taskText()).constData());
	pages->setCurrentIndex(3);
	CHECK(!editor.isVisualMode() && editor.taskText() == empty, "nor in the text:\n%s", u(editor.taskText()).constData());
	pages->setCurrentIndex(0);
	CHECK(target->isChecked() && motion->isChecked() && !orbit->isChecked(), "both are checked after the text");
	pages->setCurrentIndex(1);
	pages->setCurrentIndex(0);
	CHECK(checkBox(form, "precise")->isChecked(), "the kind of the goto is kept");
	int submitted = 0;
	QObject::connect(&editor, &SchedulerTaskEditor::applyTask, &editor, [&submitted]() { submitted++; });
	QPushButton *submit = nullptr;
	for (QPushButton *button : editor.findChildren<QPushButton*>()) if (button->text() == "Submit") submit = button;
	CHECK(submit, "the editor has Submit");
	if (submit) submit->click();
	CHECK(submitted == 0, "a target without coordinates is not submitted");
	for (QLineEditSG *edit : form->findChildren<QLineEditSG*>()) {
		edit->setText(edit->sgMode() == QLineEditSG::RA ? "10:00:00" : "+20:00:00");
		emit edit->textEdited(edit->text());
		emit edit->editingFinished();
		pages->setCurrentIndex(3);
		pages->setCurrentIndex(0);
		CHECK(!edit->text().isEmpty() && target->isChecked() && motion->isChecked(), "a typed coordinate stays after the text");
	}
	CHECK(SchedulerTask::fromText(editor.taskText()).has("target") && SchedulerTask::fromText(editor.taskText()).value("motion") == "0 0 arcsec/h"
		&& body().contains(precise_goto + step), "the coordinates add the keys and the steps:\n%s", u(editor.taskText()).constData());
	if (submit) submit->click();
	CHECK(submitted == 1, "and the task is submitted");

	// a target written in the text replaces the one that waits
	editor.newTask();
	pages->setCurrentIndex(0);
	motion->click();
	pages->setCurrentIndex(3);
	editor.findChild<QPlainTextEdit*>("SchedulerEditorText")->setPlainText("// @task A\n// @target 1:00:00 2:00:00\n");
	pages->setCurrentIndex(0);
	CHECK(target->isChecked() && !motion->isChecked() && SchedulerTask::fromText(editor.taskText()).value("target") == "1:00:00 2:00:00", "the target of the text is shown:\n%s", u(editor.taskText()).constData());

	// the values of the unchecked fields stay after the text, each comes back as it was
	const QList<QPair<QString, QString>> values = {
		{ "target", "10:00:00.123 +20:00:00.00" }, { "motion", "1.5 -2 arcsec/min" }, { "priority", "high 20" }, { "duration", "7" },
		{ "altitude", "> 35" }, { "airmass", "< 1.7" }, { "moon", "> 40 width 7" }, { "window", "22:00 .. 03:00" }, { "window", "2026-11-20 21:00 .." }, { "repeat", "3 every 60" }, { "orbit", "a 1.458 e 0.2228 i 10.83 node 304.27 peri 178.93 M 310.55 epoch 2460800.5" },
		{ "observer", "Someone" }, { "pi", "Other" }, { "project", "Survey" }
	};
	for (const auto& value : values) {
		QString header = "// @task A\n";
		if (value.first == "motion" || value.first == "altitude" || value.first == "airmass" || value.first == "moon") header += "// @target 10:00:00 +20:00:00\n";
		editor.loadTask(header + "// @" + value.first + " " + value.second + "\n\nvar sequence = new Sequence(scheduler_task.name);\nsequence.start();\n", "A");
		QCheckBox *box = editor.findChild<QCheckBox*>("TaskField_" + value.first);
		CHECK(editor.isVisualMode() && box && box->isChecked(), "@%s is shown", u(value.first).constData());
		if (!box) continue;
		box->click();
		const QString unchecked = editor.taskText();
		for (int i = 0; i < 2; i++) {
			pages->setCurrentIndex(3);
			CHECK(editor.taskText() == unchecked, "@%s is not in the text", u(value.first).constData());
			pages->setCurrentIndex(0);
		}
		CHECK(!box->isChecked() && editor.taskText() == unchecked, "@%s stays unchecked after the text", u(value.first).constData());
		box->click();
		CHECK(SchedulerTask::fromText(editor.taskText()).value(value.first) == value.second, "@%s has its value again: %s", u(value.first).constData(),
			u(SchedulerTask::fromText(editor.taskText()).value(value.first)).constData());
	}
	// the values a checked field of a new task starts from: not the defaults of the agent
	editor.newTask();
	for (const auto& value : QList<QPair<QString, QString>>({ { "transparency", "cirrus" }, { "sky", "> 20.5" }, { "seeing", "< 2" }, { "conditions", "abort" } })) {
		editor.findChild<QCheckBox*>("TaskField_" + value.first)->click();
		CHECK(SchedulerTask::fromText(editor.taskText()).value(value.first) == value.second, "a checked @%s starts from %s: %s", u(value.first).constData(), u(value.second).constData(),
			u(SchedulerTask::fromText(editor.taskText()).value(value.first)).constData());
	}

	// checked without a value it stays checked, another task starts without the values of this one
	editor.newTask();
	QCheckBox *project = editor.findChild<QCheckBox*>("TaskField_project");
	project->click();
	pages->setCurrentIndex(3);
	pages->setCurrentIndex(0);
	CHECK(project->isChecked(), "an empty field stays checked after the text");
	editor.loadTask("// @task B\n\nvar sequence = new Sequence(scheduler_task.name);\nsequence.start();\n", "B");
	CHECK(!project->isChecked() && elements->text().isEmpty(), "another task has none of the values");

	// every order of switching, with and without elements of the orbit
	const QList<QPair<QString, QCheckBox*>> boxes = { { "target", target }, { "motion", motion }, { "orbit", orbit } };
	for (const char *line : { "", "a 1.458 e 0.2228 i 10.83 node 304.27 peri 178.93 M 310.55 epoch 2460800.5" }) {
		for (int order = 0; order < 243; order++) {
			editor.loadTask(text, "A");
			elements->setText(line);
			QString when = *line ? "with elements" : "no elements";
			for (int i = 0, n = order; i < 5; i++, n /= 3) {
				boxes[n % 3].second->click();
				when += " " + boxes[n % 3].first;
				agree(when);
			}
		}
	}
}

static QComboBox *priorityClass(QWidget *form) {
	for (QComboBox *box : form->findChildren<QComboBox*>()) {
		if (box->findText("hook") >= 0 && box->findText("urgent") >= 0) return box;
	}
	return nullptr;
}

/* @priority hook: a class without a level and without the scheduling keys */
static void testHook() {
	const char *hook_task =
		"// @task     Park\n"
		"// @priority hook\n"
		"// @duration 2\n\n"
		"var sequence = new Sequence(scheduler_task.name);\n"
		"sequence.park();\n"
		"sequence.start();\n";
	SchedulerTaskEditor editor;
	editor.loadTask(hook_task, "Park");
	SchedulerTaskForm *form = editor.findChild<SchedulerTaskForm*>();
	QComboBox *priority = form ? priorityClass(form) : nullptr;
	CHECK(editor.isVisualMode() && priority && priority->currentText() == "hook" && form->isHook(), "a task with @priority hook is shown as a hook");
	if (!priority) return;
	CHECK(editor.taskText() == hook_task, "a hook task is written as loaded:\n%s", u(editor.taskText()).constData());
	CHECK(!editor.isModified(), "and is not modified");
	CHECK(!checkBox(form, "Repeat")->isEnabled() && !checkBox(form, "Time window")->isEnabled() && !checkBox(form, "Enabled")->isEnabled(), "the scheduling keys are disabled");
	CHECK(checkBox(form, "Target")->isEnabled() && checkBox(form, "Duration")->isEnabled(), "the target and the duration stay editable");

	priority->setCurrentText("high");
	SchedulerTask task = SchedulerTask::fromText(editor.taskText());
	CHECK(task.value("priority") == "high 50" && task.value("duration") == "2", "another class has a level:\n%s", u(editor.taskText()).constData());
	CHECK(checkBox(form, "Repeat")->isEnabled(), "and the scheduling keys");
	priority->setCurrentText("hook");
	CHECK(editor.taskText() == hook_task, "hook again, the task is as loaded:\n%s", u(editor.taskText()).constData());

	// the scheduling keys of a task made a hook are not written, and come back with another class
	const char *repeated =
		"// @task     Flats\n"
		"// @priority normal 40\n"
		"// @repeat   3\n\n"
		"var sequence = new Sequence(scheduler_task.name);\n"
		"sequence.start();\n";
	editor.loadTask(repeated, "Flats");
	priority->setCurrentText("hook");
	task = SchedulerTask::fromText(editor.taskText());
	CHECK(task.value("priority") == "hook" && !task.has("repeat"), "a hook has no @repeat:\n%s", u(editor.taskText()).constData());
	priority->setCurrentText("normal");
	CHECK(editor.taskText() == repeated, "another class gets it back:\n%s", u(editor.taskText()).constData());

	// and also after the task was shown as text
	editor.loadTask(repeated, "Flats");
	QTabWidget *pages = editor.findChild<QTabWidget*>("SchedulerEditorPages");
	priority->setCurrentText("hook");
	pages->setCurrentIndex(pages->count() - 1);
	CHECK(!editor.isVisualMode() && !SchedulerTask::fromText(editor.taskText()).has("repeat"), "the text of a hook has no @repeat:\n%s", u(editor.taskText()).constData());
	pages->setCurrentIndex(0);
	CHECK(editor.isVisualMode() && priority->currentText() == "hook", "back on the forms it is a hook");
	priority->setCurrentText("normal");
	CHECK(editor.taskText() == repeated, "another class after the text gets the keys and the level back:\n%s", u(editor.taskText()).constData());

	// a task loaded next does not get them
	editor.loadTask(hook_task, "Park");
	priority->setCurrentText("normal");
	CHECK(!SchedulerTask::fromText(editor.taskText()).has("repeat"), "another task does not get them:\n%s", u(editor.taskText()).constData());

	SchedulerTaskForm plain;
	QString error;
	CHECK(!plain.setHeader({ { "task", "A" }, { "priority", "hook 50" } }, &error), "@priority hook takes no level");
	CHECK(!plain.setHeader({ { "task", "A" }, { "priority", "hook" }, { "repeat", "2" } }, &error) && error.contains("@repeat"), "a hook with @repeat is refused: %s", u(error).constData());
	CHECK(!plain.setHeader({ { "task", "A" }, { "hook", "" } }, &error), "@hook is not a key any more");
	CHECK(!plain.setHeader({ { "task", "A" }, { "priority", "hook" }, { "defaults", "no" } }, &error) && error.contains("@defaults"), "a hook with @defaults is refused: %s", u(error).constData());

	// @defaults of an ordinary task: shown, written as loaded, and dropped by a hook
	const char *no_defaults =
		"// @task     Sky flats\n"
		"// @priority normal 50\n"
		"// @defaults no\n\n"
		"var sequence = new Sequence(scheduler_task.name);\n"
		"sequence.start();\n";
	editor.loadTask(no_defaults, "Sky flats");
	CHECK(editor.isVisualMode() && checkBox(form, "Restore defaults") && checkBox(form, "Restore defaults")->isChecked(), "@defaults is shown");
	CHECK(editor.taskText() == no_defaults, "and written as loaded:\n%s", u(editor.taskText()).constData());
	CHECK(!plain.setHeader({ { "task", "A" }, { "defaults", "maybe" } }, &error), "@defaults is yes or no");
	priority->setCurrentText("hook");
	CHECK(!SchedulerTask::fromText(editor.taskText()).has("defaults") && !checkBox(form, "Restore defaults")->isEnabled(), "a hook has no @defaults:\n%s", u(editor.taskText()).constData());
	priority->setCurrentText("normal");
	CHECK(SchedulerTask::fromText(editor.taskText()).value("defaults") == "no", "another class gets it back:\n%s", u(editor.taskText()).constData());
}

/* the positions of the chart, against values of the precise routines of INDIGO */
static void testSky() {
	const qint64 t = QDateTime(QDate(2026, 11, 18), QTime(18, 0), Qt::UTC).toSecsSinceEpoch();
	double sun = SchedulerSky::sunAltitude(t, 42.7, 23.3);
	CHECK(sun < -30 && sun > -45, "the Sun at 18 UTC in Sofia in November is well below the horizon: %.1f", sun);
	double noon = SchedulerSky::sunAltitude(QDateTime(QDate(2026, 3, 20), QTime(12, 7), Qt::UTC).toSecsSinceEpoch(), 0, 0);
	CHECK(noon > 88, "the Sun at noon on the equator at the equinox is near the zenith: %.1f", noon);
	double ra, dec, parallax;
	SchedulerSky::moon(t, &ra, &dec, &parallax);
	CHECK(parallax > 0.89 && parallax < 1.02 && dec > -30 && dec < 30, "the Moon has its parallax and declination: %.2f %.1f", parallax, dec);
	// M31 transits near the zenith of Sofia
	double best = -90;
	for (qint64 s = t - 12 * 3600; s < t + 12 * 3600; s += 300) best = qMax(best, SchedulerSky::targetAltitude(0.7122, 41.269, s, 42.7, 23.3));
	CHECK(best > 87 && best < 89, "M31 culminates at 90 - |42.7 - 41.3| degrees: %.1f", best);

	QPair<qint64, qint64> night = SchedulerSky::nightWindow(QDateTime(QDate(2026, 11, 18), QTime(12, 0), Qt::UTC).toSecsSinceEpoch(), 42.7, 23.3);
	QDateTime start = QDateTime::fromSecsSinceEpoch(night.first, Qt::UTC), end = QDateTime::fromSecsSinceEpoch(night.second, Qt::UTC);
	CHECK(start.time() == QTime(14, 0) && end.date() == QDate(2026, 11, 19) && end.time() == QTime(7, 0),
		"the night in Sofia, sunset 15:00 and sunrise 05:15 UTC, is shown from an hour before to an hour after: %s - %s", u(start.toString(Qt::ISODate)).constData(), u(end.toString(Qt::ISODate)).constData());
	qint64 polar_now = QDateTime(QDate(2026, 12, 21), QTime(12, 0), Qt::UTC).toSecsSinceEpoch();
	QPair<qint64, qint64> polar = SchedulerSky::nightWindow(polar_now, 80, 15);
	CHECK(polar.second - polar.first == 24 * 3600 && polar.first <= polar_now, "a night without end shows a day");

	// the selected task in the pale blue accent of the web UI
	CHECK(SchedulerSky::markedColor(true) == QColor("#8bb9fe") && SchedulerSky::markedColor(false) == QColor("#0d6efd"),
		"the selected task has the accent of the web UI: %s %s", u(SchedulerSky::markedColor(true).name()).constData(), u(SchedulerSky::markedColor(false).name()).constData());
	// the twilight in the blue and the opacities of the scheduler of the INDIGO web UI
	struct { double sun, opacity; } shades[] = { { 10, 0.55 }, { -3, 0.4 }, { -9, 0.25 }, { -15, 0.12 }, { -25, 0 } };
	for (const auto& shade : shades) {
		QColor dark = SchedulerSky::twilightShade(shade.sun, true), light = SchedulerSky::twilightShade(shade.sun, false);
		CHECK(dark.rgb() == QColor("#6c9be0").rgb() && light.rgb() == QColor("#3d7ccf").rgb() && qAbs(dark.alphaF() - shade.opacity) < 0.01 && qAbs(light.alphaF() - shade.opacity) < 0.01,
			"the sky with the Sun at %.0f degrees is the web UI blue at opacity %.2f: %s %.2f, %s %.2f", shade.sun, shade.opacity,
			u(dark.name()).constData(), dark.alphaF(), u(light.name()).constData(), light.alphaF());
	}
}

static bool busyStep(QWidget *step) {
	for (QWidget *child : step->findChildren<QWidget*>()) {
		if (child->property("stepState").toString() == "busy") return true;
	}
	return false;
}

/* only the task the scheduler runs is read only, any other can be edited and sent meanwhile */
static void testRunning() {
	const char *a = "// @task A\n\nvar sequence = new Sequence(scheduler_task.name);\nsequence.wait(1);\nsequence.start();\n";
	const char *b = "// @task B\n\nvar sequence = new Sequence(scheduler_task.name);\nsequence.wait(2);\nsequence.start();\n";
	SchedulerTaskEditor editor;
	QPushButton *apply = nullptr;
	for (QPushButton *button : editor.findChildren<QPushButton*>()) if (button->text() == "Submit") apply = button;
	editor.loadTask(a, "A");
	editor.setRunningTask("A");
	CHECK(editor.isRunning() && apply && !apply->isEnabled(), "the running task is read only");
	if (!apply) return;
	// its text can be seen but not edited, and the steps come back read only with the progress
	QTabWidget *pages = editor.findChild<QTabWidget*>("SchedulerEditorPages");
	QPlainTextEdit *text = editor.findChild<QPlainTextEdit*>("SchedulerEditorText");
	bool all_tabs = true;
	for (int i = 0; i < pages->count(); i++) all_tabs = all_tabs && pages->isTabEnabled(i);
	CHECK(all_tabs, "all the pages of the running task can be shown");
	editor.showStepStates({ 2 }, -1, 0);
	pages->setCurrentWidget(text);
	CHECK(!editor.isVisualMode() && text->isReadOnly(), "its text is shown read only");
	pages->setCurrentIndex(1);
	IndigoSequence *steps = editor.findChild<IndigoSequence*>();
	IndigoSequenceItem *step = steps ? steps->getItemAt(0) : nullptr;
	CHECK(editor.isVisualMode() && editor.isRunning() && step && step->findChild<QAbstractSpinBox*>() && !step->findChild<QAbstractSpinBox*>()->isEnabled() && busyStep(step),
		"its steps are shown again read only with their state");

	editor.newTask();
	CHECK(!editor.isRunning() && apply->isEnabled(), "a new task can be edited and sent while A runs");
	editor.loadTask(b, "B");
	CHECK(!editor.isRunning() && apply->isEnabled(), "another stored task can be edited and sent while A runs");
	editor.loadTask(a, QString());
	CHECK(!editor.isRunning() && apply->isEnabled(), "a task from a file can be edited and sent while A runs");
	apply->click();
	editor.setResult(true, QString());
	CHECK(editor.isRunning() && !apply->isEnabled(), "a file that is sent as the running task is read only");
	editor.loadTask(b, "B");
	editor.setRunningTask("B");
	CHECK(editor.isRunning(), "the next running task is read only");
	editor.setRunningTask(QString());
	CHECK(!editor.isRunning() && apply->isEnabled(), "and editable again when the run ends");
}

/* the first and the last column with the color in the rows of the image, -1 without one */
static QPair<int, int> columnsOf(const QImage& image, const QColor& color, int top, int bottom) {
	QPair<int, int> columns(-1, -1);
	for (int x = 0; x < image.width(); x++) {
		for (int y = top; y < bottom; y++) {
			if (image.pixel(x, y) != color.rgb()) continue;
			if (columns.first < 0) columns.first = x;
			columns.second = x;
			break;
		}
	}
	return columns;
}

/* The thick lines of the runs in the chart end where their bars below the time axis do and do not overlap */
static void testChartRuns() {
	SchedulerAltitudeChart chart;
	QPalette palette;
	palette.setColor(QPalette::Window, QColor(32, 32, 32));
	palette.setColor(QPalette::Base, QColor(32, 32, 32));
	palette.setColor(QPalette::WindowText, Qt::white);
	chart.setPalette(palette);
	chart.resize(500, 260);
	chart.setSite(true, 42.7, 23.3);
	// at noon: the next night without the line of the present time
	chart.setNow(QDateTime(QDate(2026, 12, 27), QTime(11, 0), Qt::UTC).toSecsSinceEpoch());
	qint64 start = QDateTime(QDate(2026, 12, 27), QTime(18, 7), Qt::UTC).toSecsSinceEpoch();
	// three runs one after the other: a flat curve, a steep one, and one without a curve of its task
	struct { const char *name; double ra, dec; int minutes, state; QColor color; } const runs[] = {
		{ "Flat", 1.6, 15.8, 91, SCHEDULER_OK, STATE_OK_TEXT },
		{ "Steep", 23.5, 20.0, 47, SCHEDULER_ALERT, STATE_ALERT_TEXT },
		{ "Orbit", 4.77, 19.1, 73, SCHEDULER_BUSY, STATE_BUSY_TEXT } };
	QList<SchedulerAltitudeChart::Target> targets;
	QList<SchedulerAltitudeChart::Run> history;
	for (const auto& one : runs) {
		SchedulerAltitudeChart::Run run;
		run.name = one.name;
		run.start = start;
		run.end = start += one.minutes * 60;
		run.state = one.state;
		run.hasTarget = true;
		run.ownTarget = one.state == SCHEDULER_BUSY;
		run.ra = one.ra;
		run.dec = one.dec;
		history.append(run);
		if (run.ownTarget) continue;
		SchedulerAltitudeChart::Target target;
		target.name = one.name;
		target.ra = one.ra;
		target.dec = one.dec;
		targets.append(target);
	}
	chart.setTargets(targets);
	chart.setHistoryRuns(history);
	for (const QString& selected : { QString(), QString("Flat"), QString("Steep"), QString("Orbit") }) {
		chart.setHighlighted(selected.isEmpty() ? QStringList() : QStringList(selected));
		QImage image = chart.grab().toImage().convertToFormat(QImage::Format_RGB32);
		// the bars are the lowest rows with the color of the first run
		int bars = image.height() - 1;
		while (bars > 0 && columnsOf(image, runs[0].color, bars, bars + 1).first < 0) bars--;
		int last = -1;
		for (const auto& one : runs) {
			QPair<int, int> bar = columnsOf(image, one.color, bars, bars + 1);
			QPair<int, int> line = columnsOf(image, one.color, 0, bars - 10);
			// the last column of a round end may be too pale for the color
			CHECK(bar.first >= 0 && line.first >= bar.first && line.first <= bar.first + 1 && line.second <= bar.second && line.second >= bar.second - 1, "%s with '%s' selected: the line is at %d-%d, the bar at %d-%d", one.name, qPrintable(selected), line.first, line.second, bar.first, bar.second);
			CHECK(last < 0 || bar.first == last + 1, "%s starts at %d, the run before ends at %d", one.name, bar.first, last);
			last = bar.second;
		}
	}
}

int main(int argc, char *argv[]) {
	qputenv("QT_QPA_PLATFORM", "offscreen");
	QApplication app(argc, argv);
	testSplit();
	testLabels();
	testHistoryFilter();
	testForm();
	testGuideTasks();
	testSubdirectory();
	testFallback();
	testBuild();
	testTargetGoto();
	testMotion();
	testOrbit();
	testOrbitEditor();
	testMotionStep();
	testTargetSwitching();
	testHook();
	testSky();
	testRunning();
	testChartRuns();
	fprintf(stderr, "%d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
