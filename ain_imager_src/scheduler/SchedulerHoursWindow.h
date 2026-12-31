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

#ifndef __SCHEDULERHOURSWINDOW_H
#define __SCHEDULERHOURSWINDOW_H

#include <QDialog>

class QToolButton;
class SchedulerAccounting;
class SchedulerHoursModel;
class SchedulerTable;

/* The window with the hours of the projects in every semester, where the semesters are added and changed. The
   projects themselves are added and changed in the Projects tab. */
class SchedulerHoursWindow : public QDialog {
	Q_OBJECT
public:
	explicit SchedulerHoursWindow(SchedulerAccounting *accounting, QWidget *parent = nullptr);

	SchedulerTable *table() const { return m_table; }

private:
	void updateTitle();
	/* the semester of the current cell, else the current one, else the last */
	QString selectedSemester() const;

	SchedulerAccounting *m_accounting;
	SchedulerHoursModel *m_model;
	SchedulerTable *m_table;
	QToolButton *m_edit;
};

#endif // __SCHEDULERHOURSWINDOW_H
