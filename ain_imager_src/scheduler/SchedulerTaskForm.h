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

#ifndef __SCHEDULERTASKFORM_H
#define __SCHEDULERTASKFORM_H

#include <QWidget>
#include <QMap>
#include <QList>
#include <QPair>
#include <functional>

class QCheckBox;
class QGridLayout;
class QLineEdit;
class QComboBox;
class QSpinBox;
class QDoubleSpinBox;
class QDateTimeEdit;
class QLabel;
class QLineEditSG;
class SchedulerAccounting;
class SchedulerProjectField;

/* The header of a scheduler task as a form. Every key except @task has a check
   box: an unchecked key is not written and the agent uses its default. A value
   that is shown but not changed is written back as it was loaded. */
class SchedulerTaskForm : public QWidget {
	Q_OBJECT
public:
	explicit SchedulerTaskForm(QWidget *parent = nullptr);

	/* Shows the header. Returns false, with the reason in error, when a key is
	   unknown or a value can not be shown; the form is then reset. */
	bool setHeader(const QList<QPair<QString, QString>>& header, QString *error, bool restoreKept = false);
	/* A hook task does not write the keys it can not have, but the form keeps them for another
	   class. Before the task is edited as text, keepHookKeys() saves them; setHeader() with
	   restoreKept shows them again when the text is still a hook. */
	void keepHookKeys();
	QList<QPair<QString, QString>> header() const;
	void reset();

	QString taskName() const;
	void setTaskName(const QString& name);
	/* the name a new task gets, until the user or the orbit search gives it one */
	static QString newTaskName() { return QStringLiteral("New task"); }
	bool hasTarget() const;
	/* the target is checked and has both coordinates */
	bool hasTargetCoordinates() const;
	bool hasMotion() const;
	/* @orbit is checked and has elements */
	bool hasOrbit() const;
	/* the body has scheduler_task.ra and dec: a target with coordinates or an orbit */
	bool hasPosition() const;
	/* the target is checked without its coordinates, or the orbit without its elements */
	bool positionMissing() const;
	/* the body has the rates: a motion or an orbit */
	bool hasRates() const;
	/* @priority hook: the task runs only as a hook */
	bool isHook() const;
	/* the keys a task with @priority hook can not have */
	static const QStringList& hookRejectedKeys();
	/* the first goto of the steps: a precise goto with the exposure, or a slew */
	bool preciseGoto() const;
	double preciseExposure() const;
	void setGoto(bool precise, double exposure);

	void setReadOnly(bool readOnly);
	/* the projects of the field of @project */
	void setAccounting(SchedulerAccounting *accounting);
	/* the page with @folder, @observer and @pi, shown apart from the form */
	QWidget *dataPage() const { return m_data_page; }

signals:
	void changed();
	/* the target, the orbit or the kind of the goto was changed by the user, or the task has no
	   position any more: hasPosition() tells which */
	void targetChanged();
	/* the motion was checked, unchecked or edited by the user */
	void motionChanged();

protected:
	void resizeEvent(QResizeEvent *event) override;
	void showEvent(QShowEvent *event) override;

private:
	/* the note of the orbit ends where the elements end */
	void alignOrbitInfo();

	struct Field {
		QString key;
		QCheckBox *enable = nullptr;
		QList<QWidget*> widgets;
		QList<QWidget*> rows;
		std::function<QString()> format;
		std::function<bool(const QString&)> parse;
		std::function<void()> reset;
	};

	void addField(const QString& key, const QString& label, const QString& tooltip, QList<QWidget*> widgets,
		std::function<QString()> format, std::function<bool(const QString&)> parse, std::function<void()> reset);
	void updateEnabled();
	void updateProjectWarning();
	/* the fields that are not in the text get the values they had before it */
	void restoreValues();
	void emitTargetChanged();
	/* what the orbit is, or why the agent will refuse it */
	void updateOrbitInfo();
	/* the rows of the chosen kind of the position, the kind follows the checked keys */
	void updatePositionKind();
	void choosePositionKind(int kind);
	bool hasNoName() const;
	void connectChanged(QWidget *widget);
	Field *field(const QString& key);
	const Field *field(const QString& key) const;

	QGridLayout *m_layout;
	QGridLayout *m_main_layout = nullptr;
	int m_main_row = 0;
	QWidget *m_data_page = nullptr;
	QList<Field> m_fields;
	int m_row = 0;
	// the columns of the values: a value, a word or a check box that joins it to the next value, a value
	int m_value_width = 0;
	int m_join_width = 0;
	bool m_readOnly = false;
	bool m_loading = false;
	bool m_target_edited = false;
	bool m_orbit_edited = false;
	// the task had a position at the last change, to tell when it is gone
	bool m_had_position = false;

	// the loaded value of a key and how the form formats it, to write unchanged values back as loaded
	QMap<QString, QPair<QString, QString>> m_loaded;
	// the keys of the loaded header in their order, the other keys follow in the order of the form
	QStringList m_order;

	struct KeptKey {
		QString key;
		bool checked = false;
		QString value;
		bool loaded = false;
		QPair<QString, QString> loaded_value;
	};
	// the keys a hook task does not write, saved by keepHookKeys()
	QList<KeptKey> m_kept;
	QStringList m_kept_order;
	int m_kept_level = -1;
	// the values of all fields, saved by keepHookKeys() too: the text has only the checked ones. Checked are
	// those not written although they are checked, as a target without coordinates and its motion
	QList<KeptKey> m_kept_values;
	QString m_kept_ra;
	QString m_kept_dec;

	QLineEdit *m_name;
	SchedulerProjectField *m_project;
	QLabel *m_project_warning;
	QComboBox *m_priority_class;
	QSpinBox *m_priority_level;
	QLineEditSG *m_target_ra;
	QLineEditSG *m_target_dec;
	QCheckBox *m_precise_goto;
	QDoubleSpinBox *m_precise_exposure;
	QLineEdit *m_orbit;
	QCheckBox *m_orbit_precise;
	QDoubleSpinBox *m_orbit_exposure;
	QLabel *m_orbit_info;
	// the target by its coordinates, @target and @motion, or by its orbit, @orbit: the other rows are hidden
	QComboBox *m_position_kind = nullptr;
	QComboBox *m_window_kind;
	QDateTimeEdit *m_window_start;
	QDateTimeEdit *m_window_end;
	QCheckBox *m_window_has_start;
	QCheckBox *m_window_has_end;
};

#endif // __SCHEDULERTASKFORM_H
