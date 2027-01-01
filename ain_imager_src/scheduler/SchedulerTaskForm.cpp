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

#include "SchedulerTaskForm.h"
#include "SchedulerTask.h"
#include "SchedulerOrbit.h"
#include "SchedulerOrbitEditor.h"
#include "SchedulerProjectField.h"
#include "widget_state.h"
#include "QLineEditSG.h"
#include "RateSpinBox.h"
#include "SexagesimalConverter.h"
#include "SelectObject.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <cmath>

#define NUMBER "([+-]?\\d+(?:\\.\\d*)?|[+-]?\\.\\d+)"

static QString number(double value) {
	return QString::number(value, 'g', 10);
}

static QDoubleSpinBox *doubleSpin(double min, double max, double step, int decimals, double value) {
	QDoubleSpinBox *spin = new QDoubleSpinBox();
	spin->setRange(min, max);
	spin->setSingleStep(step);
	spin->setDecimals(decimals);
	spin->setValue(value);
	return spin;
}

static QSpinBox *intSpin(int min, int max, int value) {
	QSpinBox *spin = new QSpinBox();
	spin->setRange(min, max);
	spin->setValue(value);
	return spin;
}

static QComboBox *combo(const QStringList& items) {
	QComboBox *box = new QComboBox();
	box->addItems(items);
	return box;
}

/* a number that fits the spin box exactly, otherwise the form can not show it */
static bool setSpin(QDoubleSpinBox *spin, const QString& text) {
	bool ok;
	double value = text.toDouble(&ok);
	if (!ok || value < spin->minimum() || value > spin->maximum()) {
		return false;
	}
	spin->setValue(value);
	return qAbs(spin->value() - value) < 1e-9;
}

static bool setSpin(QSpinBox *spin, const QString& text) {
	bool ok;
	int value = text.toInt(&ok);
	if (!ok || value < spin->minimum() || value > spin->maximum()) {
		return false;
	}
	spin->setValue(value);
	return true;
}

static bool setCombo(QComboBox *box, const QString& text) {
	int index = box->findText(text.trimmed(), Qt::MatchFixedString);
	if (index < 0) {
		return false;
	}
	box->setCurrentIndex(index);
	return true;
}

SchedulerTaskForm::SchedulerTaskForm(QWidget *parent) : QWidget(parent) {
	m_layout = new QGridLayout(this);
	m_layout->setContentsMargins(4, 4, 4, 4);
	m_layout->setVerticalSpacing(3);
	m_layout->setColumnStretch(1, 1);
	m_layout->setAlignment(Qt::AlignTop);

	// the value columns are as wide as the widest value, an absolute time of a window,
	// the join column as the widest check box between two values
	QDateTimeEdit probe_time;
	probe_time.setDisplayFormat("yyyy-MM-dd HH:mm");
	QComboBox probe_combo;
	probe_combo.addItem("astronomical");
	m_value_width = qMax(probe_time.sizeHint().width(), probe_combo.sizeHint().width());
	m_join_width = QCheckBox("precise").sizeHint().width();

	// @task
	m_name = new QLineEdit();
	m_name->setMaxLength(40);
	m_name->setPlaceholderText("required, unique, without '|'");
	addField("task", "Task name", "The name of the task, 1-40 bytes, without '|', unique", { m_name },
		[this]() { return m_name->text().trimmed(); },
		[this](const QString& value) { m_name->setText(value); return true; },
		[this]() { m_name->clear(); }
	);

	// the target by its coordinates or by its orbit, next to the name in the column of the second value,
	// the rows of the other are hidden
	m_position_kind = combo({ "coordinates", "orbital elements" });
	m_position_kind->setObjectName("TaskField_position_kind");
	m_position_kind->setToolTip("The target by its J2000 coordinates, with the motion of a moving object, or by the orbital elements\nof a comet or an asteroid from which the scheduler computes the position and the motion at every run");
	m_position_kind->setFixedWidth(m_value_width);
	connect(m_position_kind, QOverload<int>::of(&QComboBox::activated), this, &SchedulerTaskForm::choosePositionKind);
	// some room between the name and the choice, the choice stays in its column
	const int gap = 12;
	m_name->setFixedWidth(m_value_width + m_join_width + 4 - gap);
	QHBoxLayout *name_row = qobject_cast<QHBoxLayout*>(field("task")->rows.first()->layout());
	name_row->insertSpacing(name_row->indexOf(m_name) + 1, gap);
	name_row->insertWidget(name_row->indexOf(m_name) + 2, m_position_kind);

	// @project, any text: without the accounting it only names the project of the frames
	m_project = new SchedulerProjectField();
	m_project->lineEdit()->setMaxLength(56);
	m_project->lineEdit()->setPlaceholderText("ID or title");
	addField("project", "Project ID", "The project or proposal identifier, written as the FITS header PROPID; with the accounting on\nthe time of the task is charged to it. Type a part of its ID or title, or any other text", { m_project },
		[this]() { return m_project->project(); },
		[this](const QString& value) { m_project->setProject(value); return !value.trimmed().isEmpty(); },
		[this]() { m_project->setProject(QString()); }
	);
	m_project->setFixedWidth(m_name->width());
	m_project_warning = new QLabel();
	m_project_warning->setObjectName("TaskField_project_warning");
	m_project_warning->setStyleSheet(QString("color: %1;").arg(STATE_BUSY_TEXT.name()));
	QHBoxLayout *project_row = qobject_cast<QHBoxLayout*>(field("project")->rows.first()->layout());
	project_row->insertSpacing(project_row->indexOf(m_project) + 1, gap);
	project_row->insertWidget(project_row->indexOf(m_project) + 2, m_project_warning);
	connect(m_project, &SchedulerProjectField::changed, this, &SchedulerTaskForm::updateProjectWarning);
	connect(m_project->lineEdit(), &QLineEdit::textChanged, this, [this]() { if (!m_loading) emit changed(); });

	// @target
	m_target_ra = new QLineEditSG(QLineEditSG::RA);
	m_target_ra->setPlaceholderText("RA");
	m_target_ra->setToolTip("RA in hours, hh:mm:ss");
	m_target_dec = new QLineEditSG(QLineEditSG::DEC);
	m_target_dec->setPlaceholderText("Dec");
	m_target_dec->setToolTip("Dec in degrees, ±dd:mm:ss");
	QToolButton *find = new QToolButton();
	find->setIcon(QIcon(":resource/find.png"));
	find->setToolTip("Select the object from the database; a task without a name, or named '" + newTaskName() + "', gets the object name");
	connect(find, &QToolButton::clicked, this, [this, find]() {
		// a parent in the tab widget would take the frame of the popup away, as in IndigoSequenceItem
		QMenu *menu = new QMenu(window());
		SelectObjectWidget *select = new SelectObjectWidget();
		QWidgetAction *action = new QWidgetAction(menu);
		action->setDefaultWidget(select);
		menu->addAction(action);
		connect(select, &SelectObjectWidget::objectSelected, this, [this, menu](const QString &name, double ra, double dec) {
			m_target_ra->setValue(ra);
			m_target_dec->setValue(dec);
			if (hasNoName()) {
				m_name->setText(name.left(40));
			}
			menu->close();
			emit changed();
			emitTargetChanged();
		});
		menu->exec(find->mapToGlobal(QPoint(0, find->height())));
		delete menu;
	});
	// the first goto of the steps goes to the target: a precise goto with this exposure, or a slew
	m_precise_goto = new QCheckBox("precise");
	m_precise_goto->setToolTip("The first goto of the steps goes to the target.\nChecked: a precise goto that plate solves exposures of this length to center the target.\nUnchecked: a slew.");
	m_precise_exposure = doubleSpin(0, 80, 1, 1, 1);
	m_precise_exposure->setSuffix(" s");
	m_precise_exposure->setToolTip("The exposure of the precise goto");
	connect(m_precise_goto, &QCheckBox::toggled, this, [this]() {
		updateEnabled();
		emitTargetChanged();
	});
	connect(m_precise_exposure, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &SchedulerTaskForm::emitTargetChanged);
	// a typed coordinate counts when the edit is finished
	for (QLineEditSG *edit : { m_target_ra, m_target_dec }) {
		connect(edit, &QLineEdit::textEdited, this, [this]() { m_target_edited = true; });
		connect(edit, &QLineEdit::editingFinished, this, [this]() {
			if (m_target_edited) {
				m_target_edited = false;
				emitTargetChanged();
			}
		});
	}
	addField("target", "Target", "J2000 coordinates, RA in hours and Dec in degrees.\nThe body uses them as scheduler_task.ra and scheduler_task.dec: the first goto of the steps goes to them.\nIt is added when there is none, and removed when the target is unchecked.", { m_target_ra, m_target_dec, find, nullptr, m_precise_goto, m_precise_exposure },
		[this]() {
			// without both coordinates there is no target, not one at 0 0
			if (m_target_ra->text().trimmed().isEmpty() || m_target_dec->text().trimmed().isEmpty()) return QString();
			return SexagesimalConverter::doubleToString(m_target_ra->value(), 2) + " " + SexagesimalConverter::doubleToString(m_target_dec->value(), 2, true);
		},
		[this](const QString& value) {
			QStringList tokens = value.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
			if (tokens.size() != 2) return false;
			bool ok_ra, ok_dec;
			double ra = SexagesimalConverter::stringToDouble(tokens[0], &ok_ra);
			double dec = SexagesimalConverter::stringToDouble(tokens[1], &ok_dec);
			if (!ok_ra || !ok_dec || ra < 0 || ra >= 24 || dec < -90 || dec > 90) return false;
			m_target_ra->setValue(ra);
			m_target_dec->setValue(dec);
			return true;
		},
		[this]() { m_target_ra->clear(); m_target_dec->clear(); }
	);

	// @motion
	RateSpinBox *motion_ra = new RateSpinBox();
	motion_ra->setPlaceholder("RA");
	RateSpinBox *motion_dec = new RateSpinBox();
	motion_dec->setPlaceholder("Dec");
	QComboBox *motion_unit = combo({ "arcsec/h", "arcsec/min", "arcsec/s" });
	auto motion_range = [motion_ra, motion_dec, motion_unit]() {
		// at most 3600 arcsec/s in any unit
		static const double seconds[] = { 3600, 60, 1 };
		double limit = 3600 * seconds[qMax(0, motion_unit->currentIndex())];
		motion_ra->setRange(-limit, limit);
		motion_dec->setRange(-limit, limit);
	};
	connect(motion_unit, QOverload<int>::of(&QComboBox::currentIndexChanged), this, motion_range);
	motion_range();
	addField("motion", "Motion", "The motion of a comet or an asteroid from an ephemeris (JPL Horizons, MPC): the RA rate on the sky,\ndRA*cos(dec), and the Dec rate, at most 3600 arcsec/s. It needs the target and checks it.\nThe step Set Object Motion applies it: it is added after the first goto of the steps and removed when the motion or the target is unchecked.\nThe body uses them as scheduler_task.ra_rate, scheduler_task.dec_rate and scheduler_task.rate_unit.", { motion_ra, motion_dec, nullptr, new QLabel("unit"), motion_unit },
		[motion_ra, motion_dec, motion_unit]() {
			// without an exponent, the agent does not read it
			return QString::number(motion_ra->value(), 'f', QLocale::FloatingPointShortest) + " " +
				QString::number(motion_dec->value(), 'f', QLocale::FloatingPointShortest) + " " + motion_unit->currentText();
		},
		[motion_ra, motion_dec, motion_unit](const QString& value) {
			QRegularExpressionMatch match = QRegularExpression("^" NUMBER "\\s+" NUMBER "\\s+(\\S+)$").match(value.trimmed());
			if (!match.hasMatch() || !setCombo(motion_unit, match.captured(3)) || !setSpin(motion_ra, match.captured(1)) || !setSpin(motion_dec, match.captured(2))) {
				return false;
			}
			// a rate of 0 is shown, not the placeholder
			motion_ra->setRate(motion_ra->value());
			motion_dec->setRate(motion_dec->value());
			return true;
		},
		[motion_ra, motion_dec, motion_unit]() { motion_unit->setCurrentText("arcsec/h"); motion_ra->clearRate(); motion_dec->clearRate(); }
	);
	auto motion_edited = [this]() { if (!m_loading && hasMotion()) emit motionChanged(); };
	connect(motion_ra, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, motion_edited);
	connect(motion_dec, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, motion_edited);
	connect(motion_unit, QOverload<int>::of(&QComboBox::currentIndexChanged), this, motion_edited);

	// @orbit: the agent computes the position and the motion from the elements at every run, the body gets
	// them as for @target and @motion; one line of the Minor Planet Center pasted as is, or the elements by keyword
	m_orbit = new QLineEdit();
	m_orbit->setMaxLength(500);
	m_orbit->setPlaceholderText("paste an MPC line or type elements, e.g. q 0.782 e 0.955 i 74.14 node 255.87 peri 199.04 T 2024-04-21.2");
	QToolButton *edit_orbit = new QToolButton();
	edit_orbit->setObjectName("TaskField_orbit_edit");
	edit_orbit->setIcon(QIcon(":resource/edit.png"));
	edit_orbit->setToolTip("Edit the orbital elements element by element or find them by name;\na task without a name, or named '" + newTaskName() + "', gets the object name");
	connect(edit_orbit, &QToolButton::clicked, this, [this]() {
		SchedulerOrbitEditor editor(window());
		editor.setValue(m_orbit->text());
		if (editor.exec() != QDialog::Accepted) {
			return;
		}
		if (editor.value() != m_orbit->text().trimmed()) {
			m_orbit->setText(editor.value());
			m_orbit->setCursorPosition(0);
			emit changed();
			emitTargetChanged();
		}
		if (hasNoName() && !editor.foundName().isEmpty()) {
			m_name->setText(editor.foundName().remove('|').left(40).trimmed());
			emit changed();
		}
	});
	m_orbit_precise = new QCheckBox("precise");
	m_orbit_precise->setToolTip(m_precise_goto->toolTip());
	m_orbit_exposure = doubleSpin(0, 80, 1, 1, 1);
	m_orbit_exposure->setSuffix(" s");
	m_orbit_exposure->setToolTip(m_precise_exposure->toolTip());
	// one goto for the target and the orbit, the two rows show the same choice
	auto same_goto = [](QCheckBox *from, QDoubleSpinBox *from_exposure, QCheckBox *to, QDoubleSpinBox *to_exposure) {
		to->blockSignals(true);
		to_exposure->blockSignals(true);
		to->setChecked(from->isChecked());
		to_exposure->setValue(from_exposure->value());
		to->blockSignals(false);
		to_exposure->blockSignals(false);
	};
	connect(m_orbit_precise, &QCheckBox::toggled, this, [this, same_goto]() {
		same_goto(m_orbit_precise, m_orbit_exposure, m_precise_goto, m_precise_exposure);
		updateEnabled();
		emitTargetChanged();
	});
	connect(m_orbit_exposure, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, same_goto]() {
		same_goto(m_orbit_precise, m_orbit_exposure, m_precise_goto, m_precise_exposure);
		emitTargetChanged();
	});
	connect(m_precise_goto, &QCheckBox::toggled, this, [this, same_goto]() { same_goto(m_precise_goto, m_precise_exposure, m_orbit_precise, m_orbit_exposure); });
	connect(m_precise_exposure, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, same_goto]() { same_goto(m_precise_goto, m_precise_exposure, m_orbit_precise, m_orbit_exposure); });
	connect(m_orbit, &QLineEdit::textChanged, this, &SchedulerTaskForm::updateOrbitInfo);
	connect(m_orbit, &QLineEdit::textEdited, this, [this]() { m_orbit_edited = true; });
	connect(m_orbit, &QLineEdit::editingFinished, this, [this]() {
		if (m_orbit_edited) {
			m_orbit_edited = false;
			emitTargetChanged();
		}
	});
	addField("orbit", "Orbit", "The orbital elements of a comet or an asteroid: edited element by element with the button, one line of MPCORB.DAT or CometEls.txt\n"
		"of the Minor Planet Center pasted as is, or the elements by keyword, 'q AU e ecc i deg node deg peri deg T date [epoch date]' or\n"
		"'a AU e ecc i deg node deg peri deg M deg epoch date', dates YYYY-MM-DD.ddd TT or JD.\n"
		"The scheduler computes the position and the motion at every run, the body uses them as scheduler_task.ra,\n"
		"scheduler_task.dec and the rates: the first goto of the steps goes there and Set Object Motion follows it.\n"
		"It replaces the target and the motion.", { m_orbit, edit_orbit, nullptr, m_orbit_precise, m_orbit_exposure },
		[this]() { return m_orbit->text().trimmed(); },
		[this](const QString& value) {
			// the line from its start, the designation and the date of the perihelion
			m_orbit->setText(value.trimmed());
			m_orbit->setCursorPosition(0);
			return !value.trimmed().isEmpty();
		},
		[this]() { m_orbit->clear(); }
	);
	// what Ain reads from the elements, or why it can not: from the left edge of the form to the right edge of
	// the elements, wrapped, with some room before the next key
	QWidget *info_row = new QWidget();
	QVBoxLayout *info_layout = new QVBoxLayout(info_row);
	info_layout->setContentsMargins(0, 2, 0, 8);
	m_orbit_info = new QLabel();
	m_orbit_info->setObjectName("TaskField_orbit_info");
	m_orbit_info->setWordWrap(true);
	m_orbit_info->setAlignment(Qt::AlignLeft | Qt::AlignTop);
	m_orbit_info->setVisible(false);
	info_layout->addWidget(m_orbit_info, 0, Qt::AlignLeft);
	m_layout->addWidget(info_row, m_row++, 0, 1, 2);
	// @target and @motion are exclusive with @orbit
	auto exclusive = [this](const QString& key, const QStringList& others) {
		connect(field(key)->enable, &QCheckBox::toggled, this, [this, others](bool checked) {
			if (!checked || m_loading) return;
			for (const QString& other : others) field(other)->enable->setChecked(false);
		});
	};
	exclusive("orbit", { "target", "motion" });
	exclusive("target", { "orbit" });
	exclusive("motion", { "orbit" });
	// the scheduler refuses @motion without @target: the motion checks the target, without the target it goes
	connect(field("motion")->enable, &QCheckBox::toggled, this, [this](bool checked) {
		if (checked && !m_loading) field("target")->enable->setChecked(true);
	});
	connect(field("target")->enable, &QCheckBox::toggled, this, [this](bool checked) {
		if (!checked && !m_loading) field("motion")->enable->setChecked(false);
	});
	updatePositionKind();

	// @priority
	m_priority_class = combo({ "urgent", "high", "normal", "low", "hook" });
	m_priority_level = intSpin(0, 100, 50);
	connect(m_priority_class, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() { updateEnabled(); });
	addField("priority", "Priority", "The class decides first; the level 0-100 and the sky bonuses decide within a class.\nThe level of an urgent task is ignored.\nhook: the task runs only as a hook and is never scheduled as an ordinary task;\nit has no level and no scheduling keys.", { m_priority_class, m_priority_level },
		[this]() {
			if (m_priority_class->currentText() == "urgent" || m_priority_class->currentText() == "hook") return m_priority_class->currentText();
			return m_priority_class->currentText() + " " + QString::number(m_priority_level->value());
		},
		[this](const QString& value) {
			QStringList tokens = value.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
			if (tokens.isEmpty() || tokens.size() > 2 || !setCombo(m_priority_class, tokens[0])) return false;
			if (tokens[0] == "hook" && tokens.size() > 1) return false;
			m_priority_level->setValue(50);
			return tokens.size() == 1 || setSpin(m_priority_level, tokens[1]);
		},
		[this]() { m_priority_class->setCurrentText("normal"); m_priority_level->setValue(50); }
	);

	// @duration
	QSpinBox *duration = intSpin(1, 1440, 60);
	duration->setSuffix(" min");
	addField("duration", "Duration", "The expected run time; without it the scheduler estimates it from the sequence.\nIt is not a time limit.", { duration },
		[duration]() { return QString::number(duration->value()); },
		[duration](const QString& value) { return setSpin(duration, value.trimmed()); },
		[duration]() { duration->setValue(60); }
	);

	// @altitude
	QDoubleSpinBox *altitude = doubleSpin(0, 90, 1, 1, 30);
	altitude->setPrefix("> ");
	altitude->setSuffix("°");
	addField("altitude", "Altitude", "Minimum target altitude", { altitude },
		[altitude]() { return "> " + number(altitude->value()); },
		[altitude](const QString& value) {
			QRegularExpressionMatch match = QRegularExpression("^>=?\\s*" NUMBER "$").match(value.trimmed());
			return match.hasMatch() && setSpin(altitude, match.captured(1));
		},
		[altitude]() { altitude->setValue(30); }
	);

	// @airmass
	QDoubleSpinBox *airmass = doubleSpin(1, 100, 0.1, 2, 2);
	airmass->setPrefix("< ");
	addField("airmass", "Airmass", "Maximum airmass", { airmass },
		[airmass]() { return "< " + number(airmass->value()); },
		[airmass](const QString& value) {
			QRegularExpressionMatch match = QRegularExpression("^<=?\\s*" NUMBER "$").match(value.trimmed());
			return match.hasMatch() && setSpin(airmass, match.captured(1));
		},
		[airmass]() { airmass->setValue(2); }
	);

	// @ha
	QDoubleSpinBox *ha_from = doubleSpin(-12, 12, 0.5, 2, -2);
	QDoubleSpinBox *ha_to = doubleSpin(-12, 12, 0.5, 2, 2);
	QLabel *ha_dots = new QLabel("..");
	addField("ha", "Hour angle", "Allowed hour angle in hours; when 'from' is greater than 'to' the range wraps across 12h", { ha_from, ha_dots, ha_to },
		[ha_from, ha_to]() { return number(ha_from->value()) + " .. " + number(ha_to->value()); },
		[ha_from, ha_to](const QString& value) {
			QRegularExpressionMatch match = QRegularExpression("^" NUMBER "\\s*\\.\\.\\s*" NUMBER "$").match(value.trimmed());
			return match.hasMatch() && setSpin(ha_from, match.captured(1)) && setSpin(ha_to, match.captured(2));
		},
		[ha_from, ha_to]() { ha_from->setValue(-2); ha_to->setValue(2); }
	);

	// @moon
	QDoubleSpinBox *moon = doubleSpin(0, 180, 1, 1, 40);
	moon->setPrefix("> ");
	moon->setSuffix("°");
	QCheckBox *moon_has_width = new QCheckBox("width");
	moon_has_width->setToolTip("Lorentzian moon avoidance: the full distance applies at full moon, half of it 'width' days before and after");
	QDoubleSpinBox *moon_width = doubleSpin(0.5, 30, 0.5, 1, 7);
	moon_width->setSuffix(" d");
	connect(moon_has_width, &QCheckBox::toggled, this, [this]() { updateEnabled(); });
	addField("moon", "Moon distance", "Minimum distance from the Moon, ignored while the Moon is below the horizon", { moon, moon_has_width, moon_width },
		[moon, moon_has_width, moon_width]() {
			QString text = "> " + number(moon->value());
			if (moon_has_width->isChecked()) text += " width " + number(moon_width->value());
			return text;
		},
		[moon, moon_has_width, moon_width](const QString& value) {
			QRegularExpressionMatch match = QRegularExpression("^>=?\\s*" NUMBER "(?:\\s+width\\s+" NUMBER ")?$", QRegularExpression::CaseInsensitiveOption).match(value.trimmed());
			if (!match.hasMatch() || !setSpin(moon, match.captured(1))) return false;
			moon_has_width->setChecked(!match.captured(2).isEmpty());
			return match.captured(2).isEmpty() || setSpin(moon_width, match.captured(2));
		},
		[moon, moon_has_width, moon_width]() { moon->setValue(40); moon_has_width->setChecked(false); moon_width->setValue(7); }
	);
	m_fields.last().widgets.removeOne(moon_width);

	// @illumination
	QDoubleSpinBox *illumination = doubleSpin(0, 100, 5, 1, 50);
	illumination->setPrefix("< ");
	illumination->setSuffix(" %");
	addField("illumination", "Moon illumination", "Maximum Moon illumination, ignored while the Moon is below the horizon", { illumination },
		[illumination]() { return "< " + number(illumination->value()); },
		[illumination](const QString& value) {
			QRegularExpressionMatch match = QRegularExpression("^<=?\\s*" NUMBER "$").match(value.trimmed());
			return match.hasMatch() && setSpin(illumination, match.captured(1));
		},
		[illumination]() { illumination->setValue(50); }
	);

	// @twilight
	QComboBox *twilight = combo({ "none", "civil", "nautical", "astronomical" });
	addField("twilight", "Darkness", "civil, nautical and astronomical: the Sun must be below -6°, -12° or -18°", { twilight },
		[twilight]() { return twilight->currentText(); },
		[twilight](const QString& value) { return setCombo(twilight, value); },
		[twilight]() { twilight->setCurrentText("astronomical"); }
	);

	// @transparency
	QComboBox *transparency = combo({ "photometric", "clear", "cirrus", "any" });
	addField("transparency", "Transparency", "The worst transparency reported by the cloud sensors of the Auxiliary Agent that the task accepts;\na level accepts every better one. Without it the task needs clear sky.\nWithout a cloud sensor the sky counts as clear, so a photometric task never runs.", { transparency },
		[transparency]() { return transparency->currentText(); },
		[transparency](const QString& value) { return setCombo(transparency, value); },
		[transparency]() { transparency->setCurrentText("cirrus"); }
	);

	// @sky
	QDoubleSpinBox *sky = doubleSpin(0, 25, 0.1, 2, 20.5);
	sky->setPrefix("> ");
	sky->setSuffix(" mag/arcsec²");
	addField("sky", "Sky brightness", "Minimum sky brightness measured at the zenith by an SQM of the Auxiliary Agent;\nthe task runs while the sky is at least this dark, a missing reading passes", { sky },
		[sky]() { return "> " + number(sky->value()); },
		[sky](const QString& value) {
			QRegularExpressionMatch match = QRegularExpression("^>=?\\s*" NUMBER "$").match(value.trimmed());
			return match.hasMatch() && setSpin(sky, match.captured(1));
		},
		[sky]() { sky->setValue(20.5); }
	);

	// @seeing
	QDoubleSpinBox *seeing = doubleSpin(0, 5, 0.1, 2, 2);
	seeing->setPrefix("< ");
	seeing->setSuffix("\"");
	addField("seeing", "Seeing", "Maximum seeing FWHM in arcseconds reported by the Auxiliary Agent,\nscaled from the zenith to the airmass of the target; a missing reading passes", { seeing },
		[seeing]() { return "< " + number(seeing->value()); },
		[seeing](const QString& value) {
			QRegularExpressionMatch match = QRegularExpression("^<=?\\s*" NUMBER "$").match(value.trimmed());
			return match.hasMatch() && setSpin(seeing, match.captured(1));
		},
		[seeing]() { seeing->setValue(2); }
	);

	// @conditions
	QComboBox *conditions = combo({ "continue", "abort" });
	addField("conditions", "When the sky gets worse", "What happens to a running task when its transparency, sky brightness or seeing limit fails", { conditions },
		[conditions]() { return conditions->currentText(); },
		[conditions](const QString& value) { return setCombo(conditions, value); },
		[conditions]() { conditions->setCurrentText("abort"); }
	);

	// @window
	m_window_kind = combo({ "nightly", "absolute" });
	m_window_kind->setToolTip("nightly: HH:MM every night, never expires\nabsolute: YYYY-MM-DD HH:MM, the task expires when the end has passed");
	m_window_has_start = new QCheckBox("from");
	m_window_start = new QDateTimeEdit();
	m_window_start->setTimeSpec(Qt::UTC);
	m_window_has_end = new QCheckBox("to");
	m_window_end = new QDateTimeEdit();
	m_window_end->setTimeSpec(Qt::UTC);
	auto window_format = [this]() {
		QString format = m_window_kind->currentText() == "nightly" ? "HH:mm" : "yyyy-MM-dd HH:mm";
		m_window_start->setDisplayFormat(format);
		m_window_end->setDisplayFormat(format);
	};
	connect(m_window_kind, QOverload<int>::of(&QComboBox::currentIndexChanged), this, window_format);
	connect(m_window_has_start, &QCheckBox::toggled, this, [this]() { updateEnabled(); });
	connect(m_window_has_end, &QCheckBox::toggled, this, [this]() { updateEnabled(); });
	auto window_reset = [this, window_format]() {
		m_window_kind->setCurrentText("nightly");
		window_format();
		QDate today = QDateTime::currentDateTimeUtc().date();
		m_window_start->setDateTime(QDateTime(today, QTime(20, 0), Qt::UTC));
		m_window_end->setDateTime(QDateTime(today.addDays(1), QTime(4, 0), Qt::UTC));
		m_window_has_start->setChecked(true);
		m_window_has_end->setChecked(true);
	};
	window_reset();
	addField("window", "Time window", "Time window in UTC; the whole run must fit in it", { m_window_kind, m_window_has_start, m_window_start, nullptr, m_window_has_end, m_window_end },
		[this]() {
			QString format = m_window_kind->currentText() == "nightly" ? "HH:mm" : "yyyy-MM-dd HH:mm";
			QString start = m_window_has_start->isChecked() ? m_window_start->dateTime().toUTC().toString(format) : QString();
			QString end = m_window_has_end->isChecked() ? m_window_end->dateTime().toUTC().toString(format) : QString();
			return (start + " .. " + end).trimmed();
		},
		[this, window_format](const QString& value) {
			QRegularExpressionMatch match = QRegularExpression("^(?:(\\d{4}-\\d{2}-\\d{2})\\s+)?(\\d{1,2}:\\d{2})?\\s*\\.\\.\\s*(?:(\\d{4}-\\d{2}-\\d{2})\\s+)?(\\d{1,2}:\\d{2})?$").match(value.trimmed());
			if (!match.hasMatch()) return false;
			bool has_start = !match.captured(2).isEmpty();
			bool has_end = !match.captured(4).isEmpty();
			bool start_date = !match.captured(1).isEmpty();
			bool end_date = !match.captured(3).isEmpty();
			if ((!has_start && start_date) || (!has_end && end_date) || (!has_start && !has_end)) return false;
			bool absolute = start_date || end_date;
			// both ends use the same form
			if ((has_start && start_date != absolute) || (has_end && end_date != absolute)) return false;
			m_window_kind->setCurrentText(absolute ? "absolute" : "nightly");
			window_format();
			QDate today = QDateTime::currentDateTimeUtc().date();
			auto parse_end = [&](const QString& date, const QString& clock, QDateTimeEdit *edit) {
				QTime time = QTime::fromString(clock.length() == 4 ? "0" + clock : clock, "HH:mm");
				QDate day = absolute ? QDate::fromString(date, "yyyy-MM-dd") : today;
				if (!time.isValid() || !day.isValid()) return false;
				edit->setDateTime(QDateTime(day, time, Qt::UTC));
				return true;
			};
			m_window_has_start->setChecked(has_start);
			m_window_has_end->setChecked(has_end);
			return (!has_start || parse_end(match.captured(1), match.captured(2), m_window_start)) &&
				(!has_end || parse_end(match.captured(3), match.captured(4), m_window_end));
		},
		window_reset
	);
	m_fields.last().widgets.removeOne(m_window_start);
	m_fields.last().widgets.removeOne(m_window_end);

	// @repeat
	QSpinBox *repeat = intSpin(1, 10000, 2);
	repeat->setSuffix(" runs");
	QCheckBox *repeat_has_every = new QCheckBox("every");
	QSpinBox *repeat_every = intSpin(0, 100000, 30);
	repeat_every->setSuffix(" min");
	connect(repeat_has_every, &QCheckBox::toggled, this, [this]() { updateEnabled(); });
	addField("repeat", "Repeat", "The number of successful runs, with an optional pause between them", { repeat, repeat_has_every, repeat_every },
		[repeat, repeat_has_every, repeat_every]() {
			QString text = QString::number(repeat->value());
			if (repeat_has_every->isChecked()) text += " every " + QString::number(repeat_every->value());
			return text;
		},
		[repeat, repeat_has_every, repeat_every](const QString& value) {
			QRegularExpressionMatch match = QRegularExpression("^(\\d+)(?:\\s+every\\s+(\\d+))?$", QRegularExpression::CaseInsensitiveOption).match(value.trimmed());
			if (!match.hasMatch() || !setSpin(repeat, match.captured(1))) return false;
			repeat_has_every->setChecked(!match.captured(2).isEmpty());
			return match.captured(2).isEmpty() || setSpin(repeat_every, match.captured(2));
		},
		[repeat, repeat_has_every, repeat_every]() { repeat->setValue(2); repeat_has_every->setChecked(false); repeat_every->setValue(30); }
	);
	m_fields.last().widgets.removeOne(repeat_every);

	// @retry
	QSpinBox *retry = intSpin(0, 100, 1);
	retry->setSuffix(" times");
	QCheckBox *retry_has_after = new QCheckBox("after");
	QSpinBox *retry_after = intSpin(0, 100000, 10);
	retry_after->setSuffix(" min");
	connect(retry_has_after, &QCheckBox::toggled, this, [this]() { updateEnabled(); });
	addField("retry", "Retry", "Reruns after failures, shared by all runs of the task, with an optional delay", { retry, retry_has_after, retry_after },
		[retry, retry_has_after, retry_after]() {
			QString text = QString::number(retry->value());
			if (retry_has_after->isChecked()) text += " after " + QString::number(retry_after->value());
			return text;
		},
		[retry, retry_has_after, retry_after](const QString& value) {
			QRegularExpressionMatch match = QRegularExpression("^(\\d+)(?:\\s+after\\s+(\\d+))?$", QRegularExpression::CaseInsensitiveOption).match(value.trimmed());
			if (!match.hasMatch() || !setSpin(retry, match.captured(1))) return false;
			retry_has_after->setChecked(!match.captured(2).isEmpty());
			return match.captured(2).isEmpty() || setSpin(retry_after, match.captured(2));
		},
		[retry, retry_has_after, retry_after]() { retry->setValue(1); retry_has_after->setChecked(false); retry_after->setValue(10); }
	);
	m_fields.last().widgets.removeOne(retry_after);

	// @preempted
	QComboBox *preempted = combo({ "retry", "fail" });
	addField("preempted", "When preempted", "What happens to this task when an urgent task interrupts it", { preempted },
		[preempted]() { return preempted->currentText(); },
		[preempted](const QString& value) { return setCombo(preempted, value); },
		[preempted]() { preempted->setCurrentText("retry"); }
	);

	// @enabled
	QComboBox *enabled = combo({ "yes", "no" });
	addField("enabled", "Enabled", "A disabled task is kept but never selected", { enabled },
		[enabled]() { return enabled->currentText(); },
		[enabled](const QString& value) { return setCombo(enabled, value); },
		[enabled]() { enabled->setCurrentText("no"); }
	);

	// @defaults
	QComboBox *defaults = combo({ "yes", "no" });
	addField("defaults", "Restore defaults", "Whether a run starts with the steps of the restore defaults task (Hooks tab); without the key it does.\nHooks and the restore defaults task itself never get them.", { defaults },
		[defaults]() { return defaults->currentText(); },
		[defaults](const QString& value) { return setCombo(defaults, value.trimmed().toLower()); },
		[defaults]() { defaults->setCurrentText("no"); }
	);

	// free text keys
	struct TextKey { const char *key; const char *label; const char *tooltip; int length; };
	static const TextKey text_keys[] = {
		{ "folder", "Folder", "Save the frames of this task in this subfolder, shared by tasks with the same folder; 'none' leaves the folder of the Imager Agent alone", 40 },
		{ "observer", "Observer", "Written as the FITS header OBSERVER", 56 },
		{ "pi", "Principal investigator", "The principal investigator, written as the FITS header PI_NAME", 56 },
	};
	for (const TextKey& text_key : text_keys) {
		if (QString(text_key.key) == "folder") {
			// how the frames are saved and labelled has its own page
			m_main_layout = m_layout;
			m_main_row = m_row;
			m_data_page = new QWidget(this);
			m_layout = new QGridLayout(m_data_page);
			m_layout->setContentsMargins(m_main_layout->contentsMargins());
			m_layout->setVerticalSpacing(m_main_layout->verticalSpacing());
			m_layout->setColumnStretch(1, 1);
			m_layout->setAlignment(Qt::AlignTop);
			m_row = 0;
		}
		QLineEdit *edit = new QLineEdit();
		edit->setMaxLength(text_key.length);
		addField(text_key.key, text_key.label, text_key.tooltip, { edit },
			[edit]() { return edit->text().trimmed(); },
			[edit](const QString& value) { edit->setText(value.trimmed()); return !value.trimmed().isEmpty(); },
			[edit]() { edit->clear(); }
		);
	}
	m_layout = m_main_layout;
	m_row = m_main_row;

	reset();
}

void SchedulerTaskForm::addField(const QString& key, const QString& label, const QString& tooltip, QList<QWidget*> widgets,
	std::function<QString()> format, std::function<bool(const QString&)> parse, std::function<void()> reset) {
	Field field;
	field.key = key;
	field.format = format;
	field.parse = parse;
	field.reset = reset;
	field.widgets = widgets;

	/* A null widget starts a new line of the field. The lines of all fields share the columns:
	   a value, a join (a word or a check box such as "every"), a value, then the buttons. A
	   missing value or join leaves its column empty, a text spans the columns of the values. */
	const int spacing = 4;
	QWidget *row = nullptr;
	QHBoxLayout *row_layout = nullptr;
	bool expect_value = true;
	auto new_row = [&]() {
		if (row_layout) row_layout->addStretch();
		row = new QWidget();
		row_layout = new QHBoxLayout(row);
		row_layout->setContentsMargins(0, 0, 0, 0);
		row_layout->setSpacing(spacing);
		field.rows.append(row);
		expect_value = true;
	};
	new_row();
	field.widgets.clear();
	for (QWidget *widget : widgets) {
		if (widget == nullptr) {
			new_row();
			continue;
		}
		// the names let the tests find the values of a field
		if (widget->objectName().isEmpty()) widget->setObjectName(QString("TaskField_%1_%2").arg(key).arg(field.widgets.size()));
		field.widgets.append(widget);
		connectChanged(widget);
		if (qobject_cast<QToolButton*>(widget)) {
			row_layout->addWidget(widget);
			continue;
		}
		bool is_join = qobject_cast<QCheckBox*>(widget) || qobject_cast<QLabel*>(widget);
		if (is_join == expect_value) {
			// the empty column, the layout adds no spacing next to a spacing
			row_layout->addSpacing((expect_value ? m_value_width : m_join_width) + spacing);
			expect_value = !expect_value;
		}
		QLineEdit *text = qobject_cast<QLineEdit*>(widget);
		if (text && !qobject_cast<QLineEditSG*>(widget)) {
			widget->setFixedWidth(2 * m_value_width + m_join_width + 2 * spacing);
		} else {
			widget->setFixedWidth(is_join ? m_join_width : m_value_width);
		}
		if (QLabel *word = qobject_cast<QLabel*>(widget)) word->setAlignment(Qt::AlignCenter);
		row_layout->addWidget(widget);
		expect_value = !expect_value;
	}
	row_layout->addStretch();

	if (key == "task") {
		QLabel *name_label = new QLabel(label + ":");
		name_label->setStyleSheet("font-weight: bold;");
		name_label->setToolTip(tooltip);
		m_layout->addWidget(name_label, m_row, 0);
	} else {
		field.enable = new QCheckBox(label);
		field.enable->setObjectName("TaskField_" + key);
		field.enable->setToolTip(QString("@%1: %2\nUnchecked: not set, the scheduler uses its default").arg(key, tooltip));
		connect(field.enable, &QCheckBox::toggled, this, [this, key]() {
			updateEnabled();
			if (!m_loading) emit changed();
			if (key == "target") emitTargetChanged();
			if (key == "motion" && !m_loading) emit motionChanged();
			if (key == "orbit") {
				updateOrbitInfo();
				emitTargetChanged();
				// the rates of the orbit, or none without it
				if (!m_loading) emit motionChanged();
			}
		});
		m_layout->addWidget(field.enable, m_row, 0);
	}
	for (QWidget *line : field.rows) {
		line->setToolTip(QString("@%1: %2").arg(key, tooltip));
		m_layout->addWidget(line, m_row++, 1);
	}
	m_fields.append(field);
}

void SchedulerTaskForm::connectChanged(QWidget *widget) {
	auto notify = [this]() { if (!m_loading) emit changed(); };
	if (QLineEdit *edit = qobject_cast<QLineEdit*>(widget)) {
		connect(edit, &QLineEdit::textEdited, this, notify);
	} else if (QSpinBox *spin = qobject_cast<QSpinBox*>(widget)) {
		connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), this, notify);
	} else if (QDoubleSpinBox *spin = qobject_cast<QDoubleSpinBox*>(widget)) {
		connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, notify);
	} else if (QComboBox *box = qobject_cast<QComboBox*>(widget)) {
		connect(box, QOverload<int>::of(&QComboBox::currentIndexChanged), this, notify);
	} else if (QCheckBox *check = qobject_cast<QCheckBox*>(widget)) {
		connect(check, &QCheckBox::toggled, this, notify);
	} else if (QDateTimeEdit *edit = qobject_cast<QDateTimeEdit*>(widget)) {
		connect(edit, &QDateTimeEdit::dateTimeChanged, this, notify);
	}
}

SchedulerTaskForm::Field *SchedulerTaskForm::field(const QString& key) {
	for (Field& field : m_fields) {
		if (field.key == key) return &field;
	}
	return nullptr;
}

const SchedulerTaskForm::Field *SchedulerTaskForm::field(const QString& key) const {
	for (const Field& field : m_fields) {
		if (field.key == key) return &field;
	}
	return nullptr;
}

/* a task without a name of its own, empty or that of a new task, gets the name of the object found */
bool SchedulerTaskForm::hasNoName() const {
	QString name = m_name->text().trimmed();
	return name.isEmpty() || name == newTaskName();
}

void SchedulerTaskForm::choosePositionKind(int kind) {
	// the checked keys of the other kind go to this one, their values are kept
	bool orbit = kind == 1;
	Field *target = field("target");
	Field *motion = field("motion");
	Field *orbit_field = field("orbit");
	if (orbit && (target->enable->isChecked() || motion->enable->isChecked())) {
		orbit_field->enable->setChecked(true);
	} else if (!orbit && orbit_field->enable->isChecked()) {
		orbit_field->enable->setChecked(false);
		target->enable->setChecked(true);
	}
	m_position_kind->setCurrentIndex(kind);
	updatePositionKind();
}

void SchedulerTaskForm::updatePositionKind() {
	if (!m_position_kind) return;
	Field *target = field("target");
	Field *motion = field("motion");
	Field *orbit = field("orbit");
	if (!target || !motion || !orbit) return;
	// the checked keys say the kind, without any the choice stays
	if (orbit->enable->isChecked()) m_position_kind->setCurrentIndex(1);
	else if (target->enable->isChecked() || motion->enable->isChecked()) m_position_kind->setCurrentIndex(0);
	bool by_orbit = m_position_kind->currentIndex() == 1;
	for (Field *f : { target, motion }) {
		f->enable->setVisible(!by_orbit);
		for (QWidget *row : f->rows) row->setVisible(!by_orbit);
	}
	orbit->enable->setVisible(by_orbit);
	for (QWidget *row : orbit->rows) row->setVisible(by_orbit);
	m_orbit_info->parentWidget()->setVisible(by_orbit);
	m_position_kind->setEnabled(!m_readOnly);
	// the rows just shown are laid out first
	QTimer::singleShot(0, this, &SchedulerTaskForm::alignOrbitInfo);
}

void SchedulerTaskForm::updateEnabled() {
	for (Field& field : m_fields) {
		bool on = !m_readOnly && (field.enable == nullptr || field.enable->isChecked());
		if (field.enable) {
			field.enable->setEnabled(!m_readOnly);
		}
		for (QWidget *row : field.rows) {
			for (QWidget *child : row->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {
				child->setEnabled(on);
			}
		}
	}
	// a hook task has none of the scheduling keys
	if (isHook()) {
		for (const QString& key : hookRejectedKeys()) {
			Field *f = field(key);
			if (!f) continue;
			if (f->enable) f->enable->setEnabled(false);
			for (QWidget *row : f->rows) {
				for (QWidget *child : row->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {
					child->setEnabled(false);
				}
			}
		}
	}
	// the dependent parts of composite values
	m_priority_level->setEnabled(m_priority_level->isEnabled() && m_priority_class->currentText() != "urgent" && m_priority_class->currentText() != "hook");
	m_window_start->setEnabled(m_window_start->isEnabled() && m_window_has_start->isChecked());
	m_window_end->setEnabled(m_window_end->isEnabled() && m_window_has_end->isChecked());
	for (QCheckBox *option : findChildren<QCheckBox*>()) {
		// "width", "every" and "after" switch the spin box that follows them in their row
		QWidget *row = option->parentWidget();
		if (row == this || row == nullptr) continue;
		QHBoxLayout *layout = qobject_cast<QHBoxLayout*>(row->layout());
		if (!layout || option == m_window_has_start || option == m_window_has_end) continue;
		int index = layout->indexOf(option);
		if (index >= 0 && index + 1 < layout->count()) {
			QWidget *next = layout->itemAt(index + 1)->widget();
			if (next) next->setEnabled(next->isEnabled() && option->isChecked());
		}
	}
	updatePositionKind();
	updateProjectWarning();
}

void SchedulerTaskForm::setAccounting(SchedulerAccounting *accounting) {
	m_project->setAccounting(accounting);
}

void SchedulerTaskForm::updateProjectWarning() {
	// a hook runs without a project too
	const Field *project = field("project");
	QString warning, reason;
	if (project && !isHook()) {
		if (m_project->isRequired() && (!project->enable->isChecked() || m_project->project().isEmpty())) {
			warning = "Project ID is required";
			reason = "The accounting is on, a task without a project will not run";
		} else if (project->enable->isChecked() && m_project->isUnknown()) {
			warning = "Unknown project";
			reason = "The accounting does not know this project, the task will not run";
		}
	}
	m_project_warning->setText(warning);
	m_project_warning->setToolTip(reason);
	m_project_warning->setVisible(!warning.isEmpty());
}

void SchedulerTaskForm::reset() {
	m_loading = true;
	for (Field& field : m_fields) {
		field.reset();
		if (field.enable) field.enable->setChecked(false);
	}
	m_loaded.clear();
	m_order.clear();
	m_loading = false;
	m_had_position = false;
	// the coordinates unless the task has an orbit, the choice is not kept
	m_position_kind->setCurrentIndex(0);
	updateEnabled();
}

void SchedulerTaskForm::keepHookKeys() {
	m_kept.clear();
	m_kept_order.clear();
	m_kept_level = -1;
	m_kept_values.clear();
	m_kept_ra = m_target_ra->text();
	m_kept_dec = m_target_dec->text();
	QStringList written;
	for (const auto& entry : header()) written.append(entry.first);
	for (const Field& f : m_fields) {
		if (!f.enable) continue;
		KeptKey kept;
		kept.key = f.key;
		kept.value = f.format();
		kept.checked = f.enable->isChecked() && !written.contains(f.key) && !(isHook() && hookRejectedKeys().contains(f.key));
		kept.loaded = m_loaded.contains(f.key);
		if (kept.loaded) kept.loaded_value = m_loaded.value(f.key);
		m_kept_values.append(kept);
	}
	if (!isHook()) {
		return;
	}
	m_kept_level = m_priority_level->value();
	for (const QString& key : hookRejectedKeys()) {
		const Field *f = field(key);
		if (!f || !f->enable) continue;
		KeptKey kept;
		kept.key = key;
		kept.checked = f->enable->isChecked();
		kept.value = f->format();
		kept.loaded = m_loaded.contains(key);
		if (kept.loaded) kept.loaded_value = m_loaded.value(key);
		m_kept.append(kept);
	}
	m_kept_order = m_order;
}

bool SchedulerTaskForm::setHeader(const QList<QPair<QString, QString>>& header, QString *error, bool restoreKept) {
	if (!restoreKept) {
		m_kept.clear();
		m_kept_order.clear();
		m_kept_level = -1;
		m_kept_values.clear();
	}
	reset();
	m_loading = true;
	QString problem;
	for (const auto& entry : header) {
		Field *f = field(entry.first);
		if (f == nullptr) {
			problem = QString("@%1 is not a known key").arg(entry.first);
			break;
		}
		if (!f->parse(entry.second)) {
			problem = QString("@%1 has a value the form can not show: %2").arg(entry.first, entry.second);
			break;
		}
		if (f->enable) f->enable->setChecked(true);
		m_loaded[entry.first] = qMakePair(entry.second, f->format());
		m_order.append(entry.first);
	}
	m_loading = false;
	// as the agent says it
	if (problem.isEmpty() && m_order.contains("orbit")) {
		if (m_order.contains("target")) problem = "@orbit and @target are exclusive";
		else if (m_order.contains("motion")) problem = "@orbit and @motion are exclusive: the scheduler computes the motion from the orbit";
	}
	if (problem.isEmpty() && isHook()) {
		for (const QString& key : hookRejectedKeys()) {
			const Field *f = field(key);
			if (f && f->enable && f->enable->isChecked()) {
				problem = QString("@priority hook does not take @%1").arg(key);
				break;
			}
		}
	}
	if (!problem.isEmpty()) {
		reset();
		if (error) *error = problem;
		return false;
	}
	if (restoreKept && isHook()) {
		m_loading = true;
		if (m_kept_level >= 0) m_priority_level->setValue(m_kept_level);
		for (const KeptKey& kept : m_kept) {
			Field *f = field(kept.key);
			if (!f || !f->parse(kept.value)) continue;
			f->enable->setChecked(kept.checked);
			if (kept.loaded) m_loaded[kept.key] = kept.loaded_value;
			if (kept.checked && !m_order.contains(kept.key)) {
				// at its place among the keys it followed before
				int at = m_kept_order.indexOf(kept.key);
				int insert = m_order.size();
				for (int i = at + 1; at >= 0 && i < m_kept_order.size(); i++) {
					int next = m_order.indexOf(m_kept_order[i]);
					if (next >= 0) {
						insert = next;
						break;
					}
				}
				m_order.insert(insert, kept.key);
			}
		}
		m_loading = false;
	}
	if (restoreKept) restoreValues();
	m_had_position = hasPosition();
	updateEnabled();
	return true;
}

void SchedulerTaskForm::restoreValues() {
	// a position written in the text replaces the one that was not complete
	static const QStringList position_keys = { "target", "motion", "orbit" };
	bool has_position_key = false;
	for (const QString& key : position_keys) has_position_key |= field(key)->enable->isChecked();
	m_loading = true;
	for (const KeptKey& kept : m_kept_values) {
		Field *f = field(kept.key);
		if (f->enable->isChecked()) continue;
		if (kept.key == "target") {
			// as typed, one of them may be empty
			m_target_ra->setText(m_kept_ra);
			m_target_dec->setText(m_kept_dec);
		} else if (!kept.value.isEmpty() && kept.value != f->format() && !f->parse(kept.value)) {
			f->reset();
		}
		if (kept.loaded) m_loaded[kept.key] = kept.loaded_value;
		if (kept.checked && !(has_position_key && position_keys.contains(kept.key))) f->enable->setChecked(true);
	}
	m_loading = false;
}

QList<QPair<QString, QString>> SchedulerTaskForm::header() const {
	QList<QPair<QString, QString>> header;
	QStringList order = m_order;
	bool hook = isHook();
	for (const QString& key : SchedulerTask::knownKeys()) {
		if (!order.contains(key)) order.append(key);
	}
	for (const QString& key : order) {
		if (hook && hookRejectedKeys().contains(key)) continue;
		const Field *f = field(key);
		if (f == nullptr || (f->enable && !f->enable->isChecked())) continue;
		// the motion waits for the coordinates of its target, as the target does
		if (key == "motion" && hasTarget() && !hasTargetCoordinates()) continue;
		QString value = f->format();
		if (m_loaded.contains(key) && m_loaded[key].second == value) {
			value = m_loaded[key].first;
		}
		if (key != "task" && value.isEmpty()) continue;
		header.append(qMakePair(key, value));
	}
	return header;
}

QString SchedulerTaskForm::taskName() const {
	return m_name->text().trimmed();
}

void SchedulerTaskForm::setTaskName(const QString& name) {
	m_name->setText(name);
}

void SchedulerTaskForm::emitTargetChanged() {
	if (m_loading) {
		return;
	}
	bool had_position = m_had_position;
	m_had_position = hasPosition();
	if (m_had_position || had_position) {
		emit targetChanged();
	}
}

bool SchedulerTaskForm::preciseGoto() const {
	return m_precise_goto->isChecked();
}

double SchedulerTaskForm::preciseExposure() const {
	return m_precise_exposure->value();
}

void SchedulerTaskForm::setGoto(bool precise, double exposure) {
	bool loading = m_loading;
	m_loading = true;
	m_precise_goto->setChecked(precise);
	if (precise) m_precise_exposure->setValue(exposure);
	m_loading = loading;
	updateEnabled();
}

bool SchedulerTaskForm::hasTarget() const {
	const Field *f = field("target");
	return f && f->enable->isChecked();
}

bool SchedulerTaskForm::hasTargetCoordinates() const {
	return hasTarget() && !m_target_ra->text().trimmed().isEmpty() && !m_target_dec->text().trimmed().isEmpty();
}

bool SchedulerTaskForm::hasMotion() const {
	const Field *f = field("motion");
	return f && f->enable->isChecked();
}

bool SchedulerTaskForm::hasOrbit() const {
	const Field *f = field("orbit");
	return f && f->enable->isChecked() && !m_orbit->text().trimmed().isEmpty();
}

bool SchedulerTaskForm::hasPosition() const {
	return hasTargetCoordinates() || hasOrbit();
}

bool SchedulerTaskForm::positionMissing() const {
	return (hasTarget() || field("orbit")->enable->isChecked()) && !hasPosition();
}

bool SchedulerTaskForm::hasRates() const {
	return hasMotion() || hasOrbit();
}

void SchedulerTaskForm::updateOrbitInfo() {
	const Field *f = field("orbit");
	QString text = m_orbit->text().trimmed();
	if (!f || !f->enable->isChecked() || text.isEmpty()) {
		m_orbit_info->setVisible(false);
		return;
	}
	SchedulerOrbit orbit = SchedulerOrbit::parse(text);
	QString info;
	QColor color;
	if (!orbit.valid()) {
		info = "Invalid orbital elements: " + orbit.error;
		color = STATE_ALERT_TEXT;
	} else {
		info = orbit.summary();
		QString warning = orbit.epochWarning(SchedulerOrbit::julianDateOf(QDateTime::currentSecsSinceEpoch()));
		if (!warning.isEmpty()) {
			info += "\n" + warning;
			color = STATE_BUSY_TEXT;
		}
	}
	m_orbit_info->setText(info);
	m_orbit_info->setStyleSheet(color.isValid() ? QString("color: %1;").arg(color.name()) : QString());
	m_orbit_info->setVisible(true);
	alignOrbitInfo();
	QTimer::singleShot(0, this, &SchedulerTaskForm::alignOrbitInfo);
}

void SchedulerTaskForm::alignOrbitInfo() {
	// the widths of the columns are known once the form is laid out
	if (!m_orbit_info->isVisible() || !m_orbit->isVisible()) return;
	int left = m_orbit_info->parentWidget()->mapTo(this, QPoint(0, 0)).x();
	int right = m_orbit->mapTo(this, QPoint(m_orbit->width(), 0)).x();
	if (right > left) {
		// the height of the wrapped lines at that width, the row of the grid does not ask the label again
		m_orbit_info->setFixedWidth(right - left);
		m_orbit_info->setFixedHeight(m_orbit_info->heightForWidth(right - left));
	}
}

void SchedulerTaskForm::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	alignOrbitInfo();
}

void SchedulerTaskForm::showEvent(QShowEvent *event) {
	QWidget::showEvent(event);
	// after the layout of the shown form
	QTimer::singleShot(0, this, &SchedulerTaskForm::alignOrbitInfo);
}

bool SchedulerTaskForm::isHook() const {
	const Field *f = field("priority");
	return f && f->enable && f->enable->isChecked() && m_priority_class->currentText() == "hook";
}

const QStringList& SchedulerTaskForm::hookRejectedKeys() {
	static const QStringList keys = {
		"repeat", "retry", "enabled", "window", "altitude", "airmass", "ha", "moon", "illumination", "twilight", "preempted",
		"transparency", "sky", "seeing", "conditions", "defaults"
	};
	return keys;
}

void SchedulerTaskForm::setReadOnly(bool readOnly) {
	m_readOnly = readOnly;
	updateEnabled();
}
