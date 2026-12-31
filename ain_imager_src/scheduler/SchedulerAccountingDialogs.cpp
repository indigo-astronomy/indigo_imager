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

#include "SchedulerAccountingDialogs.h"
#include "SchedulerAccounting.h"
#include "SchedulerHours.h"
#include "SchedulerValueTile.h"
#include "widget_state.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QVBoxLayout>

// MARK: A dialog that makes a request

SchedulerRequestDialog::SchedulerRequestDialog(SchedulerAccounting *accounting, const QString& title, const QString& accept, QWidget *parent) : QDialog(parent), m_accounting(accounting) {
	setWindowTitle(title);
	setWindowModality(Qt::WindowModal);
	setAttribute(Qt::WA_DeleteOnClose);
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
	QVBoxLayout *layout = new QVBoxLayout(this);
	// see fitHeight()
	layout->setSizeConstraint(QLayout::SetNoConstraint);
	setMinimumWidth(MIN_WIDTH);
	m_fields = new QWidget(this);
	m_form = new QGridLayout(m_fields);
	m_form->setContentsMargins(0, 0, 0, 0);
	m_form->setColumnStretch(1, 1);
	layout->addWidget(m_fields);
	m_error = new QLabel(this);
	m_error->setObjectName("SchedulerDialogError");
	m_error->setWordWrap(true);
	m_error->setTextFormat(Qt::PlainText);
	m_error->setAlignment(Qt::AlignLeft | Qt::AlignTop);
	m_error->hide();
	layout->addWidget(m_error);
	layout->addSpacing(BUTTONS_GAP);
	m_buttons = new QHBoxLayout();
	m_buttons->addStretch();
	QPushButton *cancel = new QPushButton("Cancel", this);
	cancel->setObjectName("SchedulerDialogCancel");
	cancel->setAutoDefault(false);
	connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
	m_buttons->addWidget(cancel);
	m_accept = new QPushButton(accept, this);
	m_accept->setObjectName("SchedulerDialogAccept");
	m_accept->setDefault(true);
	connect(m_accept, &QPushButton::clicked, this, &SchedulerRequestDialog::accept);
	m_buttons->addWidget(m_accept);
	layout->addLayout(m_buttons);

	m_timeout.setSingleShot(true);
	m_timeout.setInterval(ANSWER_TIMEOUT_MS);
	connect(&m_timeout, &QTimer::timeout, this, [this]() {
		m_refused = m_waiting;
		setWaiting(false);
		showError("The scheduler did not answer");
	});
	// queued: an answer that comes while the request is sent finds the dialog waiting for it
	connect(accounting, &SchedulerAccounting::answered, this, [this](const QString& property, bool ok, const QString& message) {
		if (property == m_waiting) {
			setWaiting(false);
			if (ok) {
				QDialog::accept();
				return;
			}
			m_refused = property;
			showError(message.isEmpty() ? QString("The scheduler refused it") : message);
		} else if (property == m_refused && !message.isEmpty()) {
			// the message after its property
			if (ok) QDialog::accept();
			else showError(message);
		}
	}, Qt::QueuedConnection);
	connect(accounting, &SchedulerAccounting::changed, this, [this]() {
		// the agent is gone
		if (!m_accounting->isAvailable()) reject();
	});
}

void SchedulerRequestDialog::addRow(const QString& label, QWidget *field) {
	int row = m_form->rowCount();
	QLabel *name = new QLabel(label);
	name->setToolTip(field->toolTip());
	m_form->addWidget(name, row, 0);
	m_form->addWidget(field, row, 1);
}

void SchedulerRequestDialog::addRow(const QString& label, QLayout *field) {
	int row = m_form->rowCount();
	m_form->addWidget(new QLabel(label), row, 0);
	m_form->addLayout(field, row, 1);
}

void SchedulerRequestDialog::addNote(QLabel *note) {
	note->setWordWrap(true);
	m_form->addWidget(note, m_form->rowCount(), 0, 1, 2);
}

void SchedulerRequestDialog::addWide(QLayout *layout) {
	m_form->addLayout(layout, m_form->rowCount(), 0, 1, 2);
}

/* a text that takes no place while it is empty */
void SchedulerRequestDialog::showText(QLabel *label, const QString& text) {
	label->setText(text);
	label->setVisible(!text.isEmpty());
}

/* A window does not follow the height of a text of several lines by itself: it would cut it. The dialog is as high as
   what it shows, only its width can be changed. */
void SchedulerRequestDialog::fitHeight() {
	setMinimumWidth(qMax(int(MIN_WIDTH), layout()->totalMinimumSize().width()));
	const int height = layout()->hasHeightForWidth() ? layout()->totalHeightForWidth(width()) : layout()->totalSizeHint().height();
	if (height != minimumHeight() || height != maximumHeight()) setFixedHeight(height);
}

bool SchedulerRequestDialog::event(QEvent *event) {
	const bool done = QDialog::event(event);
	if (event->type() == QEvent::LayoutRequest || event->type() == QEvent::Polish) fitHeight();
	return done;
}

void SchedulerRequestDialog::resizeEvent(QResizeEvent *event) {
	QDialog::resizeEvent(event);
	if (event->size().width() != event->oldSize().width()) fitHeight();
}

void SchedulerRequestDialog::addButton(QPushButton *button) {
	button->setAutoDefault(false);
	// before the stretch
	int at = 0;
	while (m_buttons->itemAt(at)->widget()) at++;
	m_buttons->insertWidget(at, button);
}

void SchedulerRequestDialog::showError(const QString& text) {
	m_error->setStyleSheet(QString("color: %1;").arg(QColor(0xe6, 0x45, 0x45).name()));
	showText(m_error, text);
}

void SchedulerRequestDialog::setWaiting(bool waiting) {
	m_fields->setEnabled(!waiting);
	m_accept->setEnabled(!waiting && error().isEmpty());
	if (waiting) {
		m_timeout.start();
	} else {
		m_timeout.stop();
		m_waiting.clear();
	}
}

void SchedulerRequestDialog::inputChanged() {
	m_refused.clear();
	showText(m_error, QString());
	const QString wrong = error();
	m_accept->setEnabled(wrong.isEmpty());
	m_accept->setToolTip(wrong);
}

void SchedulerRequestDialog::accept() {
	if (!m_waiting.isEmpty()) return;
	const QString wrong = error();
	if (!wrong.isEmpty()) {
		showError(wrong);
		return;
	}
	wait(submit());
}

void SchedulerRequestDialog::wait(const QString& property) {
	if (property.isEmpty()) {
		showError("It is not in the scheduler any more");
		return;
	}
	showText(m_error, QString());
	m_refused.clear();
	m_waiting = property;
	setWaiting(true);
}

// MARK: A project

SchedulerProjectDialog::SchedulerProjectDialog(SchedulerAccounting *accounting, const QString& edited, const QString& suggested, QWidget *parent) :
	SchedulerRequestDialog(accounting, edited.isEmpty() ? "New project" : "Edit project", edited.isEmpty() ? "Add project" : "Save", parent), m_edited(edited) {
	setObjectName("SchedulerProjectDialog");
	const SchedulerProject *project = accounting->project(edited);
	if (edited.isEmpty()) {
		m_id = new QLineEdit(suggested);
		m_id->setObjectName("SchedulerProjectId");
		m_id->setToolTip("The tasks of the project have it in @project, the case does not matter;\nletters, digits, dots and dashes. It can not be changed later");
		m_id->setPlaceholderText("2026B-017");
		connect(m_id, &QLineEdit::textChanged, this, [this]() { inputChanged(); });
		addRow("Project ID", m_id);
	} else {
		QLabel *id = new QLabel(QString("<b>%1</b>").arg((project ? project->id : edited).toHtmlEscaped()));
		addRow("Project ID", id);
	}
	m_title = new QLineEdit(project ? project->title : QString());
	m_title->setObjectName("SchedulerProjectTitle");
	m_title->setPlaceholderText("Optional");
	connect(m_title, &QLineEdit::textChanged, this, [this]() { inputChanged(); });
	addRow("Title", m_title);
	if (m_id && suggested.isEmpty()) m_id->setFocus();
	else m_title->setFocus();
	inputChanged();
}

QString SchedulerProjectDialog::error() const {
	if (m_id) {
		const QString id = m_id->text().trimmed();
		QString wrong = SchedulerAccounting::projectIdError(id);
		if (!wrong.isEmpty()) return wrong;
		if (accounting()->project(id)) return QString("There is a project %1 already").arg(id);
	}
	return SchedulerAccounting::titleError(m_title->text().trimmed());
}

QString SchedulerProjectDialog::submit() {
	const QString title = m_title->text().trimmed();
	return m_id ? accounting()->addProject(m_id->text().trimmed(), title) : accounting()->setTitle(m_edited, title);
}

// MARK: A semester

static QString day_text(qint64 time) {
	return QLocale::c().toString(QDateTime::fromSecsSinceEpoch(time, Qt::UTC), "d MMM yyyy HH:mm:ss") + " UTC";
}

SchedulerSemesterDialog::SchedulerSemesterDialog(SchedulerAccounting *accounting, Mode mode, const QString& selected, QWidget *parent) :
	SchedulerRequestDialog(accounting, mode == Add ? "New semester" : "Edit semester", mode == Add ? "Add semester" : "Save", parent), m_mode(mode) {
	setObjectName("SchedulerSemesterDialog");
	if (mode == Add) {
		m_name = new QLineEdit();
		m_name->setObjectName("SchedulerSemesterName");
		m_name->setToolTip("Letters, digits, dots and dashes, like 2027A. It can not be changed later");
		connect(m_name, &QLineEdit::textChanged, this, [this]() { inputChanged(); });
		addRow("Name", m_name);
	} else {
		m_edited = new QComboBox();
		m_edited->setObjectName("SchedulerSemesterEdited");
		for (const SchedulerSemester& semester : accounting->semesters()) {
			m_edited->addItem(semester.name + (&semester == accounting->currentSemester() ? " (current)" : ""), semester.name);
		}
		m_edited->setCurrentIndex(m_edited->findData(selected));
		connect(m_edited, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { showSemester(); });
		addRow("Semester", m_edited);
	}
	auto time_field = [this](const char *name, const char *tip) {
		QDateTimeEdit *field = new QDateTimeEdit();
		field->setObjectName(name);
		field->setTimeSpec(Qt::UTC);
		field->setLocale(QLocale::c());
		field->setDisplayFormat("d MMM yyyy HH:mm:ss");
		field->setCalendarPopup(true);
		field->setToolTip(tip);
		connect(field, &QDateTimeEdit::dateTimeChanged, this, [this]() { inputChanged(); });
		return field;
	};
	m_start = time_field("SchedulerSemesterStart", "The first second of the semester, in UTC");
	addRow("Start (UTC)", m_start);
	m_end = time_field("SchedulerSemesterEnd", "The last second of the semester, in UTC");
	m_open = new QCheckBox("Open");
	m_open->setObjectName("SchedulerSemesterOpen");
	m_open->setToolTip("The semester has no end yet; only the last one can be open.\nIt ends when a later semester is added");
	connect(m_open, &QCheckBox::toggled, this, [this](bool open) {
		m_end->setEnabled(!open);
		inputChanged();
	});
	QHBoxLayout *end_layout = new QHBoxLayout();
	end_layout->addWidget(m_end, 1);
	end_layout->addWidget(m_open);
	addRow("End (UTC)", end_layout);
	if (mode == Add) {
		m_copy = new QComboBox();
		m_copy->setObjectName("SchedulerSemesterCopy");
		m_copy->setToolTip("The projects get the same hours as in this semester, nothing of them used");
		m_copy->addItem("none", QString());
		for (const SchedulerSemester& semester : accounting->semesters()) {
			int projects = accounting->projectsIn(semester.name);
			if (projects) m_copy->insertItem(1, QString("%1 (%2 %3)").arg(semester.name).arg(projects).arg(projects == 1 ? "project" : "projects"), semester.name);
		}
		connect(m_copy, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { inputChanged(); });
		addRow("Copy hours from", m_copy);
	}
	m_note = new QLabel();
	m_note->setObjectName("SchedulerSemesterNote");
	m_note->setStyleSheet("color: #8c8c8c;");
	addNote(m_note);
	if (mode == Edit) {
		QPushButton *now = new QPushButton("End now");
		now->setObjectName("SchedulerSemesterEndNow");
		now->setToolTip("Sets the end to the present time, Save ends the semester");
		connect(now, &QPushButton::clicked, this, [this]() {
			m_open->setChecked(false);
			m_end->setDateTime(QDateTime::currentDateTimeUtc());
		});
		addButton(now);
		QPushButton *remove = new QPushButton("Delete...");
		remove->setObjectName("SchedulerSemesterDelete");
		connect(remove, &QPushButton::clicked, this, &SchedulerSemesterDialog::deleteSemester);
		addButton(remove);
		showSemester();
	} else {
		suggest();
	}
}

QString SchedulerSemesterDialog::nextName(const QString& name) {
	static const QRegularExpression half("^(\\d{4})([AaBb])$"), year("^(\\d{4})$");
	QRegularExpressionMatch match = half.match(name);
	if (match.hasMatch()) {
		QString letter = match.captured(2);
		if (letter == "A") return match.captured(1) + "B";
		if (letter == "a") return match.captured(1) + "b";
		return QString::number(match.captured(1).toInt() + 1) + (letter == "B" ? "A" : "a");
	}
	match = year.match(name);
	return match.hasMatch() ? QString::number(match.captured(1).toInt() + 1) : QString();
}

/* the semester after the last one, half a year long */
void SchedulerSemesterDialog::suggest() {
	QDateTime now = QDateTime::currentDateTimeUtc();
	QDateTime start(QDate(now.date().year(), now.date().month(), 1), QTime(0, 0), Qt::UTC);
	if (!accounting()->semesters().isEmpty()) {
		const SchedulerSemester& last = accounting()->semesters().last();
		m_name->setText(nextName(last.name));
		if (last.end) {
			start = QDateTime::fromSecsSinceEpoch(last.end + 1, Qt::UTC);
		} else {
			QDate after = qMax(now.date(), QDateTime::fromSecsSinceEpoch(last.start, Qt::UTC).date()).addMonths(1);
			start = QDateTime(QDate(after.year(), after.month(), 1), QTime(0, 0), Qt::UTC);
		}
	}
	setTimes(start.toSecsSinceEpoch(), start.addMonths(6).toSecsSinceEpoch() - 1);
}

void SchedulerSemesterDialog::setTimes(qint64 start, qint64 end) {
	m_start->setDateTime(QDateTime::fromSecsSinceEpoch(start, Qt::UTC));
	m_open->setChecked(end == 0);
	m_end->setEnabled(end != 0);
	m_end->setDateTime(QDateTime::fromSecsSinceEpoch(end ? end : QDateTime::fromSecsSinceEpoch(start, Qt::UTC).addMonths(6).toSecsSinceEpoch() - 1, Qt::UTC));
	inputChanged();
}

qint64 SchedulerSemesterDialog::start() const {
	return m_start->dateTime().toSecsSinceEpoch();
}

qint64 SchedulerSemesterDialog::end() const {
	return m_open->isChecked() ? 0 : m_end->dateTime().toSecsSinceEpoch();
}

QString SchedulerSemesterDialog::editedName() const {
	return m_edited ? m_edited->currentData().toString() : QString();
}

void SchedulerSemesterDialog::showSemester() {
	const SchedulerSemester *semester = accounting()->semester(editedName());
	if (semester) setTimes(semester->start, semester->end);
	else inputChanged();
}

QString SchedulerSemesterDialog::error() const {
	if (m_mode == Add) {
		const QString name = m_name->text().trimmed();
		QString wrong = SchedulerAccounting::semesterNameError(name);
		if (!wrong.isEmpty()) return wrong;
		if (accounting()->semester(name)) return QString("There is a semester %1 already").arg(name);
	} else if (!accounting()->semester(editedName())) {
		return "Choose a semester";
	}
	if (end() && end() <= start()) return "The end must be after the start";
	return QString();
}

void SchedulerSemesterDialog::inputChanged() {
	QStringList notes;
	const QVector<SchedulerSemester>& semesters = accounting()->semesters();
	if (m_mode == Add) {
		if (!semesters.isEmpty() && semesters.last().end == 0 && start() > semesters.last().start) {
			notes << QString("The semester %1, which is open, will end at %2.").arg(semesters.last().name, day_text(start() - 1));
		}
		if (!m_copy->currentData().toString().isEmpty()) {
			notes << QString("The hours are copied from %1, nothing of them is used.").arg(m_copy->currentData().toString());
		}
	} else if (accounting()->semester(editedName())) {
		const qint64 now = QDateTime::currentSecsSinceEpoch();
		const bool ended = end() && end() <= now;
		if (accounting()->semester(editedName()) == accounting()->currentSemester() && (ended || start() > now)) {
			notes << "It will not be the current semester any more: no task of a project starts until another one is.";
		}
	}
	showText(m_note, notes.join("\n"));
	SchedulerRequestDialog::inputChanged();
}

QString SchedulerSemesterDialog::submit() {
	if (m_mode == Edit) return accounting()->editSemester(editedName(), start(), end());
	return accounting()->addSemester(m_name->text().trimmed(), start(), end(), m_copy->currentData().toString());
}

void SchedulerSemesterDialog::deleteSemester() {
	const SchedulerSemester *semester = accounting()->semester(editedName());
	if (!semester) return;
	const QString name = semester->name;
	int projects = accounting()->projectsIn(name);
	QString question = QString("Delete the semester '%1'?").arg(name);
	if (projects) question += QString("\n\nThe hours of %1 %2 in it are deleted, the history keeps their balances.").arg(projects).arg(projects == 1 ? "project" : "projects");
	if (semester == accounting()->currentSemester()) question += "\n\nIt is the current semester: no task of a project starts until another one is current.";
	if (QMessageBox::question(this, "Delete semester", question) == QMessageBox::Yes) wait(accounting()->deleteSemester(name));
}

// MARK: An adjustment

SchedulerAdjustDialog::SchedulerAdjustDialog(SchedulerAccounting *accounting, const QString& project_id, QWidget *parent) :
	SchedulerRequestDialog(accounting, "Adjust used time", "Refund", parent), m_project(project_id) {
	setObjectName("SchedulerAdjustDialog");
	const SchedulerProject *project = accounting->project(project_id);
	QLabel *name = new QLabel(project ? QString("<b>%1</b> %2").arg(project->id.toHtmlEscaped(), project->title.toHtmlEscaped()) : project_id.toHtmlEscaped());
	addRow("Project", name);
	m_semester = new QComboBox();
	m_semester->setObjectName("SchedulerAdjustSemester");
	m_semester->setToolTip("The semesters the project has hours in, ended ones too");
	for (const SchedulerSemester& semester : accounting->semesters()) {
		if (!project || !project->hours.contains(semester.name)) continue;
		const bool current = &semester == accounting->currentSemester();
		m_semester->addItem(semester.name + (current ? " (current)" : ""), semester.name);
		if (current) m_semester->setCurrentIndex(m_semester->count() - 1);
	}
	connect(m_semester, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { inputChanged(); });
	addRow("Semester", m_semester);
	m_action = new QComboBox();
	m_action->setObjectName("SchedulerAdjustAction");
	m_action->addItems({ "Refund", "Charge" });
	m_action->setToolTip("Refund gives time back to the project, it can use it again.\nCharge counts time as used by the project");
	m_time = new QLineEdit();
	m_time->setObjectName("SchedulerAdjustTime");
	m_time->setPlaceholderText("1h30");
	m_time->setToolTip("The time, like 1.5, 1h30 or 45m");
	m_time->setAlignment(Qt::AlignRight);
	connect(m_action, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { inputChanged(); });
	connect(m_time, &QLineEdit::textChanged, this, [this]() { inputChanged(); });
	QHBoxLayout *change = new QHBoxLayout();
	change->addWidget(m_action);
	change->addWidget(m_time, 1);
	addRow("Change", change);
	m_reason = new QLineEdit();
	m_reason->setObjectName("SchedulerAdjustReason");
	m_reason->setPlaceholderText("Required, it is kept in the history");
	connect(m_reason, &QLineEdit::textChanged, this, [this]() { inputChanged(); });
	addRow("Reason", m_reason);
	QHBoxLayout *result = new QHBoxLayout();
	result->setContentsMargins(0, 6, 0, 0);
	m_used = new SchedulerValueTile("SchedulerAdjustUsed");
	m_left = new SchedulerValueTile("SchedulerAdjustLeft");
	m_left->setTitle("Left");
	result->addWidget(m_used, 1);
	result->addWidget(m_left, 1);
	addWide(result);
	m_note = new QLabel();
	m_note->setObjectName("SchedulerAdjustNote");
	m_note->setTextFormat(Qt::PlainText);
	m_note->setAlignment(Qt::AlignLeft | Qt::AlignTop);
	m_note->setStyleSheet("color: #8c8c8c;");
	addNote(m_note);
	m_time->setFocus();
	// an account that changes while the dialog is open
	connect(accounting, &SchedulerAccounting::changed, this, [this](const SchedulerAccountingChange& change) {
		if (change.projects.contains(SchedulerAccounting::key(m_project))) inputChanged();
	});
	inputChanged();
}

qint64 SchedulerAdjustDialog::adjustment() const {
	qint64 seconds = 0;
	if (!SchedulerHours::parse(m_time->text(), &seconds)) return 0;
	return m_action->currentIndex() == 0 ? -seconds : seconds;
}

bool SchedulerAdjustDialog::isUnreadable() const {
	return adjustment() == 0 && !m_time->text().trimmed().isEmpty();
}

QString SchedulerAdjustDialog::error() const {
	const SchedulerProject *project = accounting()->project(m_project);
	if (!project) return "The project is not in the scheduler any more";
	if (m_semester->count() == 0) return "The project has no hours in any semester, give it hours first";
	if (m_time->text().trimmed().isEmpty()) return "Give the time";
	if (isUnreadable()) return QString("'%1' is not a time, write hours like 1.5 or 1h30").arg(m_time->text().trimmed());
	const SchedulerSemester *current = accounting()->currentSemester();
	if (current && m_semester->currentData().toString() == current->name && project->used + adjustment() < 0) {
		return "Can not refund more than the used time";
	}
	return m_reason->text().trimmed().isEmpty() ? QString("Give the reason") : QString();
}

void SchedulerAdjustDialog::inputChanged() {
	const qint64 seconds = adjustment();
	acceptButton()->setText(m_action->currentText());
	const SchedulerProject *project = accounting()->project(m_project);
	const SchedulerSemester *current = accounting()->currentSemester();
	const QString semester = m_semester->currentData().toString();
	const bool known = project && !semester.isEmpty();
	// the agent gives the used time only for the current semester
	const bool is_current = known && current && semester == current->name;
	const bool too_much = is_current && project->used + seconds < 0;
	QString note;
	if (is_current) m_used->setTitle("Used", "of " + SchedulerHours::text(project->total));
	if (too_much) {
		// it can not be made: the account stays as it is
		m_used->setWrong(SchedulerHours::text(project->used), SchedulerHours::text(-seconds - project->used) + " too much");
		m_left->setFaded(SchedulerHours::text(project->left));
	} else if (is_current) {
		const qint64 left = project->left - seconds;
		auto before = [&](qint64 time) { return seconds ? SchedulerHours::text(time) : QString(); };
		m_used->setValue(SchedulerHours::text(project->used + seconds), before(project->used));
		m_left->setValue(SchedulerHours::text(left), before(project->left));
		const int deferred = accounting()->exhaustedTasks(m_project);
		if (deferred && project->left <= 0 && left > 0) note = QString("%1 deferred %2 may start again").arg(deferred).arg(deferred == 1 ? "task" : "tasks");
		else if (project->left > 0 && left <= 0) note = "No time will be left: the tasks of this project will be deferred";
	} else if (known) {
		m_used->setTitle("Hours in " + semester);
		m_used->setValue(SchedulerHours::text(project->hours.value(semester)));
		note = "The scheduler tells its used time after the change";
	}
	m_used->setVisible(known);
	m_left->setVisible(is_current);
	// why the button is disabled; an empty field and no reason are seen in the fields
	const bool wrong = too_much || isUnreadable();
	m_note->setStyleSheet(wrong ? "color: #e64545;" : "color: #8c8c8c;");
	showText(m_note, wrong ? error() : note);
	SchedulerRequestDialog::inputChanged();
}

QString SchedulerAdjustDialog::submit() {
	return accounting()->adjust(m_project, m_semester->currentData().toString(), adjustment(), m_reason->text().trimmed());
}
