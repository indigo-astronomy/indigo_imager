// Copyright (c) 2026 Rumen G.Bogdanovski
// All rights reserved.
//
// You can use this software under the terms of 'INDIGO Astronomy
// open-source license' (see LICENSE.md).
//
// THIS SOFTWARE IS PROVIDED BY THE AUTHORS 'AS IS' AND ANY EXPRESS
// OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
// ARE DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE
// GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
// WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
// NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
// SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "SchedulerTaskEditor.h"
#include "SchedulerTaskForm.h"
#include "SchedulerTask.h"
#include "IndigoSequence.h"
#include "IndigoSequenceItem.h"
#include "SequenceItemModel.h"
#include "widget_state.h"

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSyntaxHighlighter>
#include <QTabBar>
#include <QTabWidget>
#include <QTextStream>
#include <QToolButton>
#include <QVBoxLayout>

static QString s_last_dir;

/* A light highlighter of the task text: the // @key header, comments, strings, numbers, the
   keywords of JavaScript, and the names: a name with a capital is a class, a name before "(" a
   function or a method, any other name a variable or a property. Each line is scanned once, without regular expressions, and Qt scans only
   the edited lines, and the lines after them while a block comment opens or closes. */
class SchedulerTaskHighlighter : public QSyntaxHighlighter {
public:
	// the colors are the syntax palette of widget_state.h
	explicit SchedulerTaskHighlighter(QTextDocument *document) : QSyntaxHighlighter(document) {
		m_comment.setForeground(SYNTAX_COMMENT);
		m_comment.setFontItalic(true);
		m_key.setForeground(SYNTAX_KEY);
		m_key.setFontWeight(QFont::Bold);
		m_value.setForeground(SYNTAX_VALUE);
		m_string.setForeground(SYNTAX_STRING);
		m_number.setForeground(SYNTAX_NUMBER);
		m_keyword.setForeground(SYNTAX_KEYWORD);
		m_keyword.setFontWeight(QFont::Bold);
		m_class.setForeground(SYNTAX_CLASS);
		m_function.setForeground(SYNTAX_FUNCTION);
		m_variable.setForeground(SYNTAX_VARIABLE);
	}

protected:
	void highlightBlock(const QString& text) override {
		enum { NORMAL = 0, IN_COMMENT = 1 };
		const int n = text.size();
		int i = 0;
		setCurrentBlockState(NORMAL);
		if (previousBlockState() == IN_COMMENT) {
			int end = text.indexOf("*/");
			if (end < 0) {
				setFormat(0, n, m_comment);
				setCurrentBlockState(IN_COMMENT);
				return;
			}
			setFormat(0, end + 2, m_comment);
			i = end + 2;
		} else {
			// a header line: "// @key value"
			int start = 0;
			while (start < n && text[start].isSpace()) start++;
			if (text.mid(start, 4) == QLatin1String("// @")) {
				int key_end = start + 4;
				while (key_end < n && !text[key_end].isSpace()) key_end++;
				setFormat(start, 3, m_comment);
				setFormat(start + 3, key_end - start - 3, m_key);
				setFormat(key_end, n - key_end, m_value);
				return;
			}
		}
		while (i < n) {
			const QChar c = text[i];
			const QChar next = i + 1 < n ? text[i + 1] : QChar();
			if (c == '/' && next == '/') {
				setFormat(i, n - i, m_comment);
				return;
			}
			if (c == '/' && next == '*') {
				int end = text.indexOf("*/", i + 2);
				if (end < 0) {
					setFormat(i, n - i, m_comment);
					setCurrentBlockState(IN_COMMENT);
					return;
				}
				setFormat(i, end + 2 - i, m_comment);
				i = end + 2;
			} else if (c == '"' || c == '\'' || c == '`') {
				int j = i + 1;
				while (j < n && text[j] != c) {
					j += text[j] == '\\' ? 2 : 1;
				}
				j = qMin(j + 1, n);
				setFormat(i, j - i, m_string);
				i = j;
			} else if (c.isDigit()) {
				int j = i + 1;
				while (j < n && (text[j].isLetterOrNumber() || text[j] == '.')) j++;
				setFormat(i, j - i, m_number);
				i = j;
			} else if (c.isLetter() || c == '_' || c == '$') {
				int j = i + 1;
				while (j < n && (text[j].isLetterOrNumber() || text[j] == '_' || text[j] == '$')) j++;
				if (j - i <= 10 && keywords().contains(text.mid(i, j - i))) {
					setFormat(i, j - i, m_keyword);
				} else if (c.isUpper()) {
					setFormat(i, j - i, m_class);
				} else {
					int k = j;
					while (k < n && (text[k] == ' ' || text[k] == '\t')) k++;
					setFormat(i, j - i, k < n && text[k] == '(' ? m_function : m_variable);
				}
				i = j;
			} else {
				i++;
			}
		}
	}

private:
	static const QSet<QString>& keywords() {
		static const QSet<QString> words = {
			"break", "case", "catch", "class", "const", "continue", "default", "delete", "do", "else",
			"false", "finally", "for", "function", "if", "in", "instanceof", "let", "new", "null",
			"of", "return", "switch", "this", "throw", "true", "try", "typeof", "undefined", "var",
			"void", "while"
		};
		return words;
	}

	QTextCharFormat m_comment, m_key, m_value, m_string, m_number, m_keyword, m_class, m_function, m_variable;
};

SchedulerTaskEditor::SchedulerTaskEditor(QWidget *parent) : QWidget(parent) {
	setObjectName("SchedulerTaskEditor");
	QVBoxLayout *layout = new QVBoxLayout(this);

	QHBoxLayout *toolbar = m_toolbar = new QHBoxLayout();
	toolbar->setContentsMargins(1, 1, 1, 1);
	m_edit_state = new QLabel();
	m_edit_state->setObjectName("SchedulerEditorState");
	m_edit_state->setTextFormat(Qt::RichText);
	toolbar->addWidget(m_edit_state);
	toolbar->addStretch(1);

	m_new_button = new QToolButton();
	m_new_button->setText("New");
	m_new_button->setIcon(QIcon(":resource/plus.png"));
	m_new_button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_new_button->setToolTip("Start a new task");
	connect(m_new_button, &QToolButton::clicked, this, &SchedulerTaskEditor::onNew);
	toolbar->addWidget(m_new_button);

	m_open_button = new QToolButton();
	m_open_button->setIcon(QIcon(":resource/folder.png"));
	m_open_button->setToolTip("Open a task file for editing");
	connect(m_open_button, &QToolButton::clicked, this, &SchedulerTaskEditor::onOpenFile);
	toolbar->addWidget(m_open_button);

	m_save_button = new QToolButton();
	m_save_button->setIcon(QIcon(":resource/save.png"));
	m_save_button->setToolTip("Save the task to a file");
	connect(m_save_button, &QToolButton::clicked, this, &SchedulerTaskEditor::onSaveFile);
	toolbar->addWidget(m_save_button);

	toolbar->addSpacing(12);

	// the same room around the text of both buttons, not the minimum width of the push buttons
	const char *button_style = "min-width: 0px; padding: 3px 10px;";
	m_apply_button = new QPushButton("Submit");
	m_apply_button->setStyleSheet(button_style);
	m_apply_button->setToolTip("Store the task in the scheduler: the stored task it was opened from, or the one with its name, is updated\nand keeps its state and counters; otherwise it is added as a new task");
	connect(m_apply_button, &QPushButton::clicked, this, [this]() {
		if (warnPositionMissing(true)) return;
		m_submitted_text = taskText();
		m_submitted_stored = true;
		setStatus(QString());
		emit applyTask(m_server_name, m_submitted_text);
	});
	toolbar->addWidget(m_apply_button);

	m_urgent_button = new QPushButton("Submit one-off");
	m_urgent_button->setStyleSheet(button_style);
	m_urgent_button->setToolTip("Run this task once, as urgent: it interrupts the running task as soon as its own constraints hold.\nIt is not stored and is removed after its run, it is counted in one-off done or one-off failed.");
	connect(m_urgent_button, &QPushButton::clicked, this, [this]() {
		if (warnPositionMissing(true)) return;
		if (QMessageBox::question(this, "Submit one-off task",
			"The one-off task is urgent: it interrupts the running task as soon as its constraints hold.\n\nSubmit it?") == QMessageBox::Yes) {
			m_submitted_text = taskText();
			m_submitted_stored = false;
			setStatus(QString());
			emit submitUrgent(m_submitted_text);
		}
	});
	toolbar->addWidget(m_urgent_button);
	layout->addLayout(toolbar);

	// the task and the answer of the scheduler on a line of their own, the toolbar keeps its room
	QHBoxLayout *header = new QHBoxLayout();
	header->setContentsMargins(1, 1, 1, 1);
	header->setSpacing(12);
	m_title = new QLabel();
	m_title->setObjectName("SchedulerEditorTitle");
	m_title->setStyleSheet("QLabel { font-weight: bold; }");
	header->addWidget(m_title, 0, Qt::AlignTop);
	m_status = new QLabel();
	m_status->setObjectName("SchedulerEditorStatus");
	m_status->setWordWrap(true);
	m_status->setTextFormat(Qt::RichText);
	m_status->setVisible(false);
	// the answer of the scheduler on the right, under Submit
	m_status->setAlignment(Qt::AlignRight | Qt::AlignTop);
	header->addWidget(m_status, 1, Qt::AlignTop);
	layout->addLayout(header);

	// Scheduling, Steps and Data edit the task in forms, Text edits all of it as JavaScript;
	// the pages of the side that is not edited are filled from the other one when shown
	m_pages = new QTabWidget();
	m_pages->setObjectName("SchedulerEditorPages");
	// the pages fill the tab pane, as the sequence editor fills its frame in the Sequence tab
	m_pages->setStyleSheet("QTabWidget#SchedulerEditorPages > QStackedWidget { padding: 0px; }");
	layout->addWidget(m_pages, 1);

	m_form = new SchedulerTaskForm();
	QScrollArea *form_scroll = new QScrollArea();
	form_scroll->setWidget(m_form);
	form_scroll->setWidgetResizable(true);
	form_scroll->setFrameShape(QFrame::NoFrame);
	m_form_page = form_scroll;
	QScrollArea *data_scroll = new QScrollArea();
	data_scroll->setWidget(m_form->dataPage());
	data_scroll->setWidgetResizable(true);
	data_scroll->setFrameShape(QFrame::NoFrame);
	m_data_page = data_scroll;
	m_body = new IndigoSequence();
	m_body->setTaskMode(true);
	connect(m_form, &SchedulerTaskForm::targetChanged, this, [this]() {
		if (!m_form->hasPosition()) {
			removeTargetFromSteps();
			return;
		}
		applyTargetToSteps();
		// a motion set before the target waits for the goto, an orbit has its motion
		if (m_form->hasRates()) applyMotionToSteps(false);
	});
	connect(m_form, &SchedulerTaskForm::motionChanged, this, [this]() { applyMotionToSteps(true); });
	// the steps show the header of the task in a card, a double click on it edits the header
	connect(m_form, &SchedulerTaskForm::changed, this, &SchedulerTaskEditor::updateHeaderCard);
	connect(m_body, &IndigoSequence::headerActivated, this, [this]() {
		m_pages->setCurrentWidget(m_form_page);
	});
	connect(m_pages, &QTabWidget::currentChanged, this, &SchedulerTaskEditor::onPageChanged);

	m_text = new QPlainTextEdit();
	m_text->setObjectName("SchedulerEditorText");
	m_text->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	m_text->setLineWrapMode(QPlainTextEdit::NoWrap);
	m_text->setTabStopDistance(4 * m_text->fontMetrics().horizontalAdvance(' '));
	new SchedulerTaskHighlighter(m_text->document());
	// the task is compared with the one in the scheduler at every change of the forms, the steps
	// or the text
	connect(m_form, &SchedulerTaskForm::changed, this, &SchedulerTaskEditor::updateEditState);
	connect(m_body, &IndigoSequence::changed, this, &SchedulerTaskEditor::updateEditState);
	connect(m_text, &QPlainTextEdit::textChanged, this, &SchedulerTaskEditor::updateEditState);

	m_pages->addTab(m_form_page, "Scheduling");
	m_pages->setTabToolTip(0, "The header of the task: when and how the scheduler runs it");
	m_pages->addTab(m_body, "Steps");
	m_pages->setTabToolTip(1, "The sequence the task runs");
	m_pages->addTab(m_data_page, "Data");
	m_pages->setTabToolTip(2, "Where the frames are saved, and the observer and the principal investigator written to their FITS headers");
	m_pages->addTab(m_text, "Text");
	m_pages->setTabToolTip(3, "The whole task as JavaScript with its // @key header.\nA task with code other than steps can only be edited as text.");

	newTask();
}

void SchedulerTaskEditor::setAccounting(SchedulerAccounting *accounting) {
	m_form->setAccounting(accounting);
}

void SchedulerTaskEditor::showPage(QWidget *page) {
	m_switching = true;
	m_pages->setCurrentWidget(page);
	m_switching = false;
}

void SchedulerTaskEditor::onPageChanged() {
	if (m_switching) {
		return;
	}
	QWidget *page = m_pages->currentWidget();
	if (page == m_text) {
		if (!m_text_mode) {
			m_form->keepHookKeys();
			m_text->setPlainText(taskText());
			warnPositionMissing(false);
			m_text_mode = true;
		}
	} else if (m_text_mode) {
		QString error;
		if (!showVisual(m_text->toPlainText(), &error, page, true)) {
			showPage(m_text);
			setStatus("Task can only be edited as text", StatusAlert, QString("Can not show the task as steps, edit it as text: %1").arg(error));
			return;
		}
		setStatus(QString());
		if (m_running) {
			// the steps were loaded again: read only, with the progress of the run
			emit m_body->enable(false);
			showStepStates(m_step_states, m_loop_step, m_loop_iteration);
		}
	} else if (page == m_form_page) {
		// the steps may have been edited: the form shows the goto they have now
		showGotoOfSteps();
	}
	updateButtons();
}

void SchedulerTaskEditor::updateHeaderCard() {
	QString name;
	QList<QPair<QString, QString>> details;
	for (const auto& key : m_form->header()) {
		if (key.first == "task") {
			name = key.second;
		} else if (key.first != "folder" && key.first != "observer" && key.first != "pi") {
			// the keys of the Data page are not about the scheduling, the others are shown as in the text of the task
			details.append({ "@" + key.first, key.second });
		}
	}
	m_body->setHeaderCard(name, details, "The scheduling of the task, double click to edit it");
}

bool SchedulerTaskEditor::warnPositionMissing(bool refused) {
	if (!isVisualMode() || !m_form->positionMissing()) {
		return false;
	}
	bool target = m_form->hasTarget();
	QString reason = target ? "Target is enabled but has no coordinates" : "Orbit is enabled but has no orbital elements";
	setStatus(target ? "Target not set" : "Orbit not set", refused ? StatusAlert : StatusWarning,
		refused ? "Task not submitted: " + reason : reason + ", it is left out of the task");
	return true;
}

bool SchedulerTaskEditor::isVisualMode() const {
	return !m_text_mode;
}

QString SchedulerTaskEditor::taskText() const {
	if (!isVisualMode()) {
		return m_text->toPlainText();
	}
	SchedulerTask task;
	task.setHeader(m_form->header());
	task.setBody(m_body->makeScriptFromView());
	return task.toText();
}

bool SchedulerTaskEditor::isModified() const {
	return taskText() != m_saved_text;
}

bool SchedulerTaskEditor::showVisual(const QString& text, QString *error, QWidget *page, bool keepHookKeys) {
	m_steps_with_target.clear();
	SchedulerTask task = SchedulerTask::fromText(text);
	// a comment alone on its line is kept with the step after it, any other is code the steps can not show
	if (!m_form->setHeader(task.header(), error, keepHookKeys)) {
		return false;
	}
	updateHeaderCard();
	if (task.body().trimmed().isEmpty()) {
		m_body->clear();
	} else if (!m_body->loadScriptExact(task.body(), error)) {
		m_form->reset();
		return false;
	}
	showGotoOfSteps();
	m_text_mode = false;
	if (page) {
		showPage(page);
	} else if (m_pages->currentWidget() == m_text) {
		showPage(m_body);
	}
	return true;
}

// the first goto of the steps that runs, a slew or a precise goto, in a repeat as well
static FunctionCall *first_goto(QVector<FunctionCall>& calls) {
	for (FunctionCall& call : calls) {
		if (call.omitted) {
			continue;
		}
		if (call.functionName == SC_SLEW || call.functionName == SC_PRECISE_GOTO) {
			return &call;
		}
		if (FunctionCall *nested = first_goto(call.nestedCalls)) {
			return nested;
		}
	}
	return nullptr;
}

void SchedulerTaskEditor::showGotoOfSteps() {
	if (!m_steps_with_target.isEmpty()) {
		// the goto waits for the target, the form keeps its kind
		return;
	}
	QVector<FunctionCall> calls = m_body->functionCallsFromView();
	FunctionCall *call = first_goto(calls);
	if (!call && m_form->positionMissing()) {
		// the goto is added with the coordinates, of the kind chosen in the form
		return;
	}
	bool precise = call && call->functionName == SC_PRECISE_GOTO && !call->parameters.isEmpty();
	m_form->setGoto(precise, precise ? call->parameters.first().toDouble() : m_form->preciseExposure());
}

// a step that follows the motion of the task
static bool is_task_motion(const FunctionCall& call) {
	return call.functionName == SC_SET_OBJECT_MOTION && call.parameters.contains(TASK_MOTION_RA);
}

// a goto to the target of the task that runs, or a step that follows its motion
static bool needs_task_position(const FunctionCall& call) {
	bool is_goto = call.functionName == SC_SLEW || call.functionName == SC_PRECISE_GOTO;
	return is_task_motion(call) || (is_goto && !call.omitted && call.parameters.contains(TASK_TARGET_RA));
}

// removes the steps that match, their comments stay with the step after them
static bool remove_steps(QVector<FunctionCall>& calls, bool (*matches)(const FunctionCall&)) {
	bool removed = false;
	for (int i = 0; i < calls.size(); i++) {
		if (matches(calls[i])) {
			QStringList comments = calls[i].comments;
			calls.remove(i);
			if (!comments.isEmpty()) {
				if (i == calls.size()) {
					FunctionCall end;
					end.omitted = false;
					calls.append(end);
				}
				calls[i].comments = comments + calls[i].comments;
			}
			i--;
			removed = true;
		} else if (remove_steps(calls[i].nestedCalls, matches)) {
			removed = true;
		}
	}
	return removed;
}

void SchedulerTaskEditor::removeTargetFromSteps() {
	QVector<FunctionCall> calls = m_body->functionCallsFromView();
	const QVector<FunctionCall> before = calls;
	if (!remove_steps(calls, needs_task_position)) {
		return;
	}
	m_body->viewFromFunctionCalls(calls);
	m_steps_with_target = before;
	m_script_without_target = m_body->makeScriptFromView();
	setStatus("Goto removed", StatusOk, "The goto to the target removed from the steps, the task has no target");
	updateButtons();
}

void SchedulerTaskEditor::applyTargetToSteps() {
	// the first goto goes to the task target, a new one is the first step
	QVector<FunctionCall> calls = m_body->functionCallsFromView();
	bool restored = !m_steps_with_target.isEmpty() && m_body->makeScriptFromView() == m_script_without_target;
	if (restored) {
		// the steps were not edited since the target was unchecked, its goto is back at its place
		calls = m_steps_with_target;
		if (!m_form->hasRates()) remove_steps(calls, is_task_motion);
	}
	m_steps_with_target.clear();
	FunctionCall *call = first_goto(calls);
	FunctionCall target_goto;
	target_goto.omitted = false;
	target_goto.objectName = m_body->sequenceVariable();
	if (m_form->preciseGoto()) {
		target_goto.functionName = SC_PRECISE_GOTO;
		target_goto.parameters = QStringList() << QString::number(m_form->preciseExposure(), 'g', 10) << TASK_TARGET_RA << TASK_TARGET_DEC;
	} else {
		target_goto.functionName = SC_SLEW;
		target_goto.parameters = QStringList() << TASK_TARGET_RA << TASK_TARGET_DEC;
	}
	if (call) {
		if (!restored && call->functionName == target_goto.functionName && call->parameters == target_goto.parameters) {
			return;
		}
		call->functionName = target_goto.functionName;
		call->parameters = target_goto.parameters;
	} else {
		// after the constructor of the sequence
		calls.insert(calls.isEmpty() ? 0 : 1, target_goto);
	}
	m_body->viewFromFunctionCalls(calls);
	if (restored) {
		setStatus("Goto added", StatusOk, "The goto to the target is back in the steps");
	} else if (call) {
		setStatus("Goto updated", StatusOk, "The first goto now goes to the target");
	} else {
		bool precise = m_form->preciseGoto();
		setStatus(precise ? "Goto added" : "Slew added", StatusOk,
			QString("%1 to the target added as the first step").arg(precise ? "Precise goto" : "Slew"));
	}
	updateButtons();
}

// the first object motion of the steps that runs, in a repeat as well
static FunctionCall *first_motion(QVector<FunctionCall>& calls) {
	for (FunctionCall& call : calls) {
		if (call.omitted) {
			continue;
		}
		if (call.functionName == SC_SET_OBJECT_MOTION) {
			return &call;
		}
		if (FunctionCall *nested = first_motion(call.nestedCalls)) {
			return nested;
		}
	}
	return nullptr;
}

// puts the call after the first goto that runs, in its repeat if it is in one
static bool insert_after_goto(QVector<FunctionCall>& calls, const FunctionCall& added) {
	for (int i = 0; i < calls.size(); i++) {
		if (calls[i].omitted) {
			continue;
		}
		if (calls[i].functionName == SC_SLEW || calls[i].functionName == SC_PRECISE_GOTO) {
			i++;
			// some mounts reset the offset with the track rate, the motion comes after it
			while (i < calls.size() && (calls[i].functionName == SC_SET_TRACK_RATE || calls[i].functionName == SC_ENABLE_TRACKING)) i++;
			calls.insert(i, added);
			return true;
		}
		if (insert_after_goto(calls[i].nestedCalls, added)) {
			return true;
		}
	}
	return false;
}

void SchedulerTaskEditor::applyMotionToSteps(bool followMotion) {
	if (!m_form->hasRates()) {
		// without @motion or @orbit the rates of the task are not defined and the step would fail
		QVector<FunctionCall> calls = m_body->functionCallsFromView();
		if (remove_steps(calls, is_task_motion)) {
			m_body->viewFromFunctionCalls(calls);
			setStatus("Motion removed", StatusOk, "Set Object Motion removed from the steps, the task has no motion");
			updateButtons();
		}
		return;
	}
	if (!m_form->hasPosition()) {
		return;
	}
	QVector<FunctionCall> calls = m_body->functionCallsFromView();
	const QStringList rates = { TASK_MOTION_RA, TASK_MOTION_DEC, TASK_MOTION_UNIT };
	if (FunctionCall *call = first_motion(calls)) {
		if (!followMotion || call->parameters == rates) {
			return;
		}
		call->parameters = rates;
		m_body->viewFromFunctionCalls(calls);
		setStatus("Motion updated", StatusOk, "The first Set Object Motion now follows the motion of the task");
		updateButtons();
		return;
	}
	if (!first_goto(calls)) {
		// the rates are converted at the declination of the mount, it has to be at the target
		applyTargetToSteps();
		calls = m_body->functionCallsFromView();
	}
	FunctionCall motion;
	motion.omitted = false;
	motion.objectName = m_body->sequenceVariable();
	motion.functionName = SC_SET_OBJECT_MOTION;
	motion.parameters = rates;
	if (!insert_after_goto(calls, motion)) {
		return;
	}
	m_body->viewFromFunctionCalls(calls);
	setStatus("Motion added", StatusOk, "Set Object Motion added after the goto to the target");
	updateButtons();
}

void SchedulerTaskEditor::showText(const QString& text) {
	m_text->setPlainText(text);
	m_text_mode = true;
	showPage(m_text);
}

void SchedulerTaskEditor::loadTask(const QString& text, const QString& serverName) {
	m_loading = true;
	// another task opens on its steps, the same task shown again keeps its page
	bool other = serverName.isEmpty() || serverName != m_server_name;
	m_server_name = serverName;
	// the same task shown again, as the scheduler stored it, keeps the answer of the submit
	bool was_text = m_text_mode;
	if (other) {
		setStatus(QString());
	}
	QString error;
	if (!showVisual(text, &error)) {
		showText(text);
		if (other || !was_text) {
			setStatus("Task can only be edited as text", StatusWarning, QString("Can not show the task as steps, edit it as text: %1").arg(error));
		}
	} else if (other) {
		showPage(m_body);
	}
	m_saved_text = taskText();
	m_loading = false;
	updateRunning();
	updateTitle();
	updateButtons();
}

void SchedulerTaskEditor::newTask() {
	m_server_name.clear();
	m_steps_with_target.clear();
	m_form->reset();
	m_form->setTaskName(SchedulerTaskForm::newTaskName());
	updateHeaderCard();
	m_body->clear();
	m_form->setGoto(false, 1);
	m_text_mode = false;
	showPage(m_body);
	setStatus(QString());
	m_saved_text = taskText();
	updateRunning();
	updateTitle();
	updateButtons();
}

void SchedulerTaskEditor::loadCopy(const QString& text) {
	loadTask(scheduler_copy_task(text), QString());
	// nothing has the copy yet, it is a change to send or save, as in the INDIGO web UI
	m_saved_text.clear();
	updateButtons();
}

void SchedulerTaskEditor::addLeadingWidget(QWidget *widget) {
	m_toolbar->insertWidget(0, widget);
	m_toolbar->insertSpacing(1, 8);
}

bool SchedulerTaskEditor::confirmDiscard() {
	if (!isModified()) {
		return true;
	}
	// the name the task has in the editor, it may have been renamed
	QString name = SchedulerTask::fromText(taskText()).name().trimmed();
	if (name.isEmpty()) name = m_server_name;
	QString task = name.isEmpty() ? QString("The edited task") : QString("Task '%1'").arg(name);
	return QMessageBox::question(this, "Task modified",
		QString("%1 has changes that are not submitted or saved.\n\nDiscard them?").arg(task)) == QMessageBox::Yes;
}

void SchedulerTaskEditor::onNew() {
	if (confirmDiscard()) {
		newTask();
	}
}

void SchedulerTaskEditor::onOpenFile() {
	if (!confirmDiscard()) {
		return;
	}
	QString file_name = QFileDialog::getOpenFileName(this, "Open Task", s_last_dir.isEmpty() ? QDir::homePath() : s_last_dir,
		"Task files (*.task *.js);;All files (*)");
	if (file_name.isEmpty()) {
		return;
	}
	QFile file(file_name);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		QMessageBox::critical(this, "Open Task", QString("Can not open %1: %2").arg(file_name, file.errorString()));
		return;
	}
	s_last_dir = QFileInfo(file_name).absolutePath();
	QTextStream in(&file);
	QString text = in.readAll();
	// the title has the name in the task, as for any task that is not in the scheduler
	emit logMessage(QString("Task loaded from %1").arg(file_name), false);
	loadTask(text, QString());
	if (m_status->isHidden()) {
		setStatus("Task loaded");
	}
}

void SchedulerTaskEditor::onSaveFile() {
	QString text = taskText();
	QString name = SchedulerTask::fromText(text).name();
	name.replace(QRegularExpression("[^A-Za-z0-9._ +-]"), "_");
	if (name.isEmpty()) {
		name = "untitled";
	}
	QString dir = s_last_dir.isEmpty() ? QDir::homePath() : s_last_dir;
	QString file_name = QFileDialog::getSaveFileName(this, "Save Task", QDir(dir).filePath(name + ".task"),
		"Task files (*.task);;All files (*)");
	if (file_name.isEmpty()) {
		return;
	}
	QFile file(file_name);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
		QMessageBox::critical(this, "Save Task", QString("Can not save %1: %2").arg(file_name, file.errorString()));
		return;
	}
	s_last_dir = QFileInfo(file_name).absolutePath();
	QTextStream out(&file);
	out << text;
	if (m_server_name.isEmpty()) {
		m_saved_text = text;
	}
	setStatus("Task saved", StatusOk, QString("Task saved to %1").arg(file_name));
}

void SchedulerTaskEditor::setResult(bool ok, const QString& message, bool logged) {
	if (ok) {
		// the scheduler has the text that was submitted, edits made since are not in it; an
		// urgent task is not stored, the editor keeps the stored task it shows
		if (m_submitted_stored) {
			QString name = SchedulerTask::fromText(m_submitted_text).name();
			if (!name.isEmpty()) {
				m_server_name = name;
			}
			m_saved_text = m_submitted_text;
		}
		// the message of the scheduler is in the log already
		setStatus("Accepted", StatusOk, logged ? QString() : message);
	} else {
		setStatus("Rejected", StatusAlert, logged ? QString() : message);
	}
	updateRunning();
	updateTitle();
	updateButtons();
}

void SchedulerTaskEditor::forgetStoredTask() {
	if (m_server_name.isEmpty()) {
		return;
	}
	m_server_name.clear();
	updateRunning();
	updateTitle();
	updateButtons();
}

void SchedulerTaskEditor::setRunningTask(const QString& name) {
	m_running_task = name;
	updateRunning();
}

void SchedulerTaskEditor::updateRunning() {
	setRunning(!m_running_task.isEmpty() && m_running_task.compare(m_server_name, Qt::CaseInsensitive) == 0);
}

void SchedulerTaskEditor::setRunning(bool running) {
	if (m_running == running) {
		return;
	}
	m_running = running;
	if (running && isVisualMode()) {
		// the steps show the progress of the run
		showPage(m_body);
	}
	m_form->setReadOnly(running);
	emit m_body->enable(!running);
	m_text->setReadOnly(running);
	if (!running) {
		m_body->setIdle();
		m_step_states.clear();
	}
	updateTitle();
	updateButtons();
}

void SchedulerTaskEditor::showStepStates(const QVector<int>& states, int loopStep, int loopIteration) {
	// kept to show them again when the steps are shown after the text
	m_step_states = states;
	m_loop_step = loopStep;
	m_loop_iteration = loopIteration;
	if (!m_running || !isVisualMode() || states.size() != m_body->executedItemCount()) {
		return;
	}
	for (int i = 0; i < states.size(); i++) {
		IndigoSequenceItem *item = m_body->getItemAt(m_body->getItemIndexByExecutedStep(i));
		if (!item) continue;
		switch (states[i]) {
			case 1: item->setOk(); break;      // INDIGO_OK_STATE
			case 2: item->setBusy(); m_body->scrollToItem(m_body->getItemIndexByExecutedStep(i)); break;
			case 3: item->setAlert(); break;
			default: item->setIdle(); break;
		}
		item->setIteration(i == loopStep ? loopIteration + 1 : 0);
	}
}

void SchedulerTaskEditor::updateTitle() {
	if (m_server_name.isEmpty()) {
		// a task not in the scheduler has the name written in it
		QString name = SchedulerTask::fromText(taskText()).name().trimmed();
		m_title->setText(name.isEmpty() ? SchedulerTaskForm::newTaskName() : name);
	} else {
		m_title->setText(m_server_name);
	}
}

void SchedulerTaskEditor::updateButtons() {
	m_apply_button->setEnabled(!m_running);
	m_urgent_button->setEnabled(!m_running);
	m_new_button->setEnabled(true);
	m_open_button->setEnabled(true);
	updateEditState();
}

void SchedulerTaskEditor::updateEditState() {
	QString led, text;
	if (m_running) {
		led = "led-orange";
		text = "Running, read only";
	} else if (m_server_name.isEmpty()) {
		led = "led-grey";
		text = "Not in the scheduler";
	} else if (isModified()) {
		led = "led-blue";
		text = "Modified, not submitted";
	} else {
		led = "led-green";
		text = "Same as in the scheduler";
	}
	QString html = QString("<img src=\":resource/%1.png\"> %2").arg(led, text);
	if (m_edit_state->text() != html) {
		m_edit_state->setText(html);
	}
}

void SchedulerTaskEditor::setStatus(const QString& text, StatusKind kind, const QString& log) {
	if (!log.isEmpty()) {
		emit logMessage(log, kind == StatusAlert);
	}
	// the LED of the state, as the rest of the scheduler
	const char *led = kind == StatusAlert ? "led-red" : kind == StatusWarning ? "led-orange" : "led-green";
	QString html = QString("<img src=\":resource/%1.png\"> ").arg(led);
	m_status->setText(html + text.toHtmlEscaped());
	m_status->setVisible(!text.isEmpty());
}
