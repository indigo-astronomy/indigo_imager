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

#ifndef __SCHEDULERPROJECTSPAGE_H
#define __SCHEDULERPROJECTSPAGE_H

#include <QFrame>
#include <QPointer>

class QCheckBox;
class QLabel;
class QPushButton;
class SchedulerAccounting;
class SchedulerHoursWindow;
class SchedulerProjectButtons;
class SchedulerTable;

/* The Projects tab: the current semester and the accounts of the projects in it. It needs only the accounting. */
class SchedulerProjectsPage : public QFrame {
	Q_OBJECT
public:
	explicit SchedulerProjectsPage(SchedulerAccounting *accounting, QWidget *parent = nullptr);

	SchedulerTable *table() const { return m_table; }
	void selectProject(const QString& id);
	/* the project is selected and its hours in the current semester are edited; a project the agent does not know is
	   added first */
	void giveHours(const QString& id);
	void newProject(const QString& id);

public slots:
	void showHours();

signals:
	void showTasks(const QString& project);
	void showHistory(const QString& project);

private:
	void updatePage();

	SchedulerAccounting *m_accounting;
	QCheckBox *m_enabled;
	SchedulerTable *m_table;
	QLabel *m_hint;
	SchedulerProjectButtons *m_buttons;
	QPushButton *m_show_tasks;
	QPushButton *m_show_history;
	QPointer<SchedulerHoursWindow> m_hours;
};

#endif // __SCHEDULERPROJECTSPAGE_H
