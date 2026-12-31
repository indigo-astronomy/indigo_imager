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

#ifndef __SCHEDULERPROJECTBUTTONS_H
#define __SCHEDULERPROJECTBUTTONS_H

#include <QWidget>

class QToolButton;
class SchedulerAccounting;

/* The buttons that add, edit, adjust and delete a project, with their dialogs. */
class SchedulerProjectButtons : public QWidget {
	Q_OBJECT
public:
	explicit SchedulerProjectButtons(SchedulerAccounting *accounting, QWidget *parent = nullptr);

	/* the selected project, by its key or ID, empty for none */
	void setProject(const QString& project);

	/* suggested: the ID of the new project */
	void newProject(const QString& suggested = QString());
	void editProject();
	void adjustProject();
	void deleteProject();

private:
	void updateButtons();

	SchedulerAccounting *m_accounting;
	QString m_project;
	QToolButton *m_edit;
	QToolButton *m_adjust;
	QToolButton *m_delete;
};

#endif // __SCHEDULERPROJECTBUTTONS_H
