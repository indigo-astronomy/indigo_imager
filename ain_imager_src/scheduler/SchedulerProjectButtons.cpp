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

#include "SchedulerProjectButtons.h"
#include "SchedulerAccounting.h"
#include "SchedulerAccountingDialogs.h"
#include "SchedulerButton.h"

#include <QHBoxLayout>
#include <QMessageBox>

SchedulerProjectButtons::SchedulerProjectButtons(SchedulerAccounting *accounting, QWidget *parent) : QWidget(parent), m_accounting(accounting) {
	QHBoxLayout *layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	auto button = [&](const char *name, const QString& icon, const QString& text, const QString& tooltip) {
		QToolButton *b = scheduler_button(name, icon, text, tooltip, this);
		layout->addWidget(b);
		return b;
	};
	connect(button("SchedulerProjectNew", ":resource/plus.png", "New project", "Add a project"), &QToolButton::clicked, this, [this]() { newProject(); });
	m_edit = button("SchedulerProjectEdit", ":resource/pencil.png", "Edit project", "Change the title of the selected project");
	connect(m_edit, &QToolButton::clicked, this, &SchedulerProjectButtons::editProject);
	m_adjust = button("SchedulerProjectAdjust", ":resource/clock.png", "Adjust time", "Give used time back to the selected project or charge it");
	connect(m_adjust, &QToolButton::clicked, this, &SchedulerProjectButtons::adjustProject);
	m_delete = button("SchedulerProjectDelete", ":resource/delete.png", "", "Delete the selected project");
	connect(m_delete, &QToolButton::clicked, this, &SchedulerProjectButtons::deleteProject);
	connect(accounting, &SchedulerAccounting::changed, this, &SchedulerProjectButtons::updateButtons);
	updateButtons();
}

void SchedulerProjectButtons::setProject(const QString& project) {
	m_project = project;
	updateButtons();
}

void SchedulerProjectButtons::updateButtons() {
	const SchedulerProject *project = m_accounting->project(m_project);
	m_edit->setEnabled(project);
	m_delete->setEnabled(project);
	// only the time of a project with hours can be adjusted
	m_adjust->setEnabled(project && !project->hours.isEmpty());
}

void SchedulerProjectButtons::newProject(const QString& suggested) {
	(new SchedulerProjectDialog(m_accounting, QString(), suggested, window()))->open();
}

void SchedulerProjectButtons::editProject() {
	if (m_accounting->project(m_project)) (new SchedulerProjectDialog(m_accounting, m_project, QString(), window()))->open();
}

void SchedulerProjectButtons::adjustProject() {
	if (m_accounting->project(m_project)) (new SchedulerAdjustDialog(m_accounting, m_project, window()))->open();
}

void SchedulerProjectButtons::deleteProject() {
	const SchedulerProject *project = m_accounting->project(m_project);
	if (!project) return;
	const QString id = project->id;
	QString question = QString("Delete the project '%1'?\n\nIts hours in all semesters are deleted, the history keeps its balances.").arg(project->title.isEmpty() ? id : id + " " + project->title);
	if (project->tasks) question += QString("\n\nIt has %1 %2: they are kept, but with the accounting on they do not start without a project.").arg(project->tasks).arg(project->tasks == 1 ? "task" : "tasks");
	if (QMessageBox::question(this, "Delete project", question) == QMessageBox::Yes) m_accounting->deleteProject(id);
}
