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

#ifndef __SCHEDULERACCOUNTINGDIALOGS_H
#define __SCHEDULERACCOUNTINGDIALOGS_H

#include <QDialog>
#include <QTimer>

class QCheckBox;
class QComboBox;
class QDateTimeEdit;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class SchedulerAccounting;
class SchedulerValueTile;

/* A dialog that makes one request and waits for the answer of the agent: it closes when the agent accepts it, and
   stays open and tells why when it is refused. It does not block the application, show it with open(). */
class SchedulerRequestDialog : public QDialog {
	Q_OBJECT
public:
	SchedulerRequestDialog(SchedulerAccounting *accounting, const QString& title, const QString& accept, QWidget *parent);

	void accept() override;

	static const int ANSWER_TIMEOUT_MS = 10000;
	static const int MIN_WIDTH = 440;
	static const int BUTTONS_GAP = 10;	// over the buttons, more than between the fields

protected:
	void addRow(const QString& label, QWidget *field);
	void addRow(const QString& label, QLayout *field);
	void addNote(QLabel *note);
	/* over both columns */
	void addWide(QLayout *layout);
	static void showText(QLabel *label, const QString& text);
	/* the row of the buttons, a button added to it is on the left */
	void addButton(QPushButton *button);
	QPushButton *acceptButton() const { return m_accept; }
	SchedulerAccounting *accounting() const { return m_accounting; }

	/* what is wrong with the input, empty when it can be sent */
	virtual QString error() const = 0;
	/* sends the request, gives the property that is answered */
	virtual QString submit() = 0;
	/* the input changed: checks it again; a dialog shows its preview here */
	virtual void inputChanged();
	/* sends a request of another button, with the same wait for the answer */
	void wait(const QString& property);

	bool event(QEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;

private:
	void fitHeight();
	void setWaiting(bool waiting);
	void showError(const QString& text);

	SchedulerAccounting *m_accounting;
	QGridLayout *m_form;
	QWidget *m_fields;
	QLabel *m_error;
	QHBoxLayout *m_buttons;
	QPushButton *m_accept;
	QTimer m_timeout;
	// the property of the request on its way, and of the one refused, whose message can come later
	QString m_waiting;
	QString m_refused;
};

/* A new project, or another title for a project. */
class SchedulerProjectDialog : public SchedulerRequestDialog {
	Q_OBJECT
public:
	/* edited: the ID of the project to edit, empty for a new one; suggested: the ID of the new one */
	SchedulerProjectDialog(SchedulerAccounting *accounting, const QString& edited, const QString& suggested, QWidget *parent);

protected:
	QString error() const override;
	QString submit() override;

private:
	QString m_edited;
	QLineEdit *m_id = nullptr;
	QLineEdit *m_title;
};

/* The start and the end of a semester, for a new one and to edit one. */
class SchedulerSemesterDialog : public SchedulerRequestDialog {
	Q_OBJECT
public:
	enum Mode { Add, Edit };
	/* selected: the semester to edit, the user can choose another one */
	SchedulerSemesterDialog(SchedulerAccounting *accounting, Mode mode, const QString& selected, QWidget *parent);

	/* "2027A" after "2026B", empty when the names have no such order */
	static QString nextName(const QString& name);

protected:
	QString error() const override;
	QString submit() override;
	void inputChanged() override;

private:
	void suggest();
	void showSemester();
	void setTimes(qint64 start, qint64 end);
	qint64 start() const;
	qint64 end() const;
	QString editedName() const;
	void deleteSemester();

	Mode m_mode;
	QLineEdit *m_name = nullptr;
	QComboBox *m_edited = nullptr;
	QDateTimeEdit *m_start;
	QDateTimeEdit *m_end;
	QCheckBox *m_open;
	QComboBox *m_copy = nullptr;
	QLabel *m_note;
};

/* Gives time back to a project or charges it, with the reason. */
class SchedulerAdjustDialog : public SchedulerRequestDialog {
	Q_OBJECT
public:
	SchedulerAdjustDialog(SchedulerAccounting *accounting, const QString& project, QWidget *parent);

protected:
	QString error() const override;
	QString submit() override;
	void inputChanged() override;

private:
	/* the signed time, 0 while it is not a time */
	qint64 adjustment() const;
	/* something is typed that is not a time */
	bool isUnreadable() const;

	QString m_project;
	QComboBox *m_semester;
	QComboBox *m_action;
	QLineEdit *m_time;
	QLineEdit *m_reason;
	// the account after the change
	SchedulerValueTile *m_used;
	SchedulerValueTile *m_left;
	QLabel *m_note;
};

#endif // __SCHEDULERACCOUNTINGDIALOGS_H
