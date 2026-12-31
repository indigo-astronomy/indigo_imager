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

#include "SchedulerProjectsPage.h"
#include "SchedulerAccounting.h"
#include "SchedulerButton.h"
#include "SchedulerFilterField.h"
#include "SchedulerHoursWindow.h"
#include "SchedulerProjectButtons.h"
#include "SchedulerProjectModels.h"
#include "SchedulerSemesterStrip.h"
#include "SchedulerTable.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

SchedulerProjectsPage::SchedulerProjectsPage(SchedulerAccounting *accounting, QWidget *parent) : QFrame(parent), m_accounting(accounting) {
	setObjectName("SchedulerProjectsPage");
	setFrameShape(QFrame::StyledPanel);
	setContentsMargins(0, 0, 0, 0);
	QVBoxLayout *layout = new QVBoxLayout(this);

	QHBoxLayout *top = new QHBoxLayout();
	m_enabled = new QCheckBox("Accounting on");
	m_enabled->setObjectName("SchedulerAccounting");
	m_enabled->setToolTip("Only the tasks of the projects with hours left in the current semester start, and the time of their successful runs is charged.\n"
		"The hooks always run. Off, the scheduler runs all tasks; the semesters, the projects and the hours can still be edited");
	connect(m_enabled, &QCheckBox::clicked, this, [this](bool on) {
		// the box shows what the agent has
		m_enabled->setChecked(m_accounting->isEnabled());
		m_accounting->setEnabled(on);
	});
	top->addWidget(m_enabled);
	top->addStretch();
	QToolButton *hours = scheduler_button("SchedulerShowHours", ":resource/calendar.png", "Semesters...", "Add and change the semesters, and give hours to the projects in each of them", this);
	connect(hours, &QToolButton::clicked, this, &SchedulerProjectsPage::showHours);
	top->addWidget(hours);
	layout->addLayout(top);
	layout->addWidget(new SchedulerSemesterStrip(accounting));

	SchedulerFilterField *filter = new SchedulerFilterField("SchedulerProjectsFilter", "Filter by ID or title");
	filter->setToolTip("Show only the projects whose ID or title contains this text, ignoring case");
	layout->addWidget(filter);
	m_table = new SchedulerTable(new SchedulerAccountsModel(accounting, this));
	m_table->setObjectName("SchedulerProjects");
	m_table->setStretchColumn(SchedulerAccountsModel::Title);
	layout->addWidget(m_table);
	connect(filter, &QLineEdit::textChanged, m_table, &SchedulerTable::setFilter);
	m_hint = new QLabel();
	m_hint->setObjectName("SchedulerProjectsHint");
	m_hint->setStyleSheet("color: #8c8c8c;");
	m_hint->setWordWrap(true);
	layout->addWidget(m_hint);

	QHBoxLayout *buttons = new QHBoxLayout();
	m_buttons = new SchedulerProjectButtons(accounting);
	buttons->addWidget(m_buttons);
	buttons->addStretch();
	auto button = [&](const char *name, const QString& text, const QString& tooltip) {
		QPushButton *b = new QPushButton(text);
		b->setObjectName(name);
		b->setToolTip(tooltip);
		buttons->addWidget(b);
		return b;
	};
	m_show_tasks = button("SchedulerShowTasks", "Show tasks", "The tasks of the selected project in the Tasks tab");
	m_show_history = button("SchedulerShowHistory", "Show history", "The runs, the hours and the adjustments of the selected project in the History tab");
	auto selected = [this]() {
		const SchedulerProject *project = m_accounting->project(m_table->selectedKey());
		return project ? project->id : QString();
	};
	connect(m_show_tasks, &QPushButton::clicked, this, [this, selected]() { emit showTasks(selected()); });
	connect(m_show_history, &QPushButton::clicked, this, [this, selected]() { emit showHistory(selected()); });
	layout->addLayout(buttons);

	connect(m_table, &SchedulerTable::keySelected, this, [this](const QString& key) {
		m_buttons->setProject(key);
		updatePage();
	});
	connect(m_table, &SchedulerTable::keyActivated, m_buttons, &SchedulerProjectButtons::editProject);
	connect(accounting, &SchedulerAccounting::changed, this, &SchedulerProjectsPage::updatePage);
	updatePage();
}

void SchedulerProjectsPage::updatePage() {
	m_enabled->setChecked(m_accounting->isEnabled());
	const bool selected = !m_table->selectedKey().isEmpty();
	m_show_tasks->setEnabled(selected);
	// the history has the projects of its rows only while the accounting is on
	m_show_history->setEnabled(selected && m_accounting->isEnabled());
	QString hint;
	if (m_accounting->projects().isEmpty()) hint = "There are no projects. A task belongs to the project in its @project.";
	else if (!m_accounting->currentSemester()) hint = "Without a current semester the projects have no hours, and with the accounting on no task starts.";
	m_hint->setText(hint);
	m_hint->setVisible(!hint.isEmpty());
}

void SchedulerProjectsPage::showHours() {
	if (!m_hours) m_hours = new SchedulerHoursWindow(m_accounting, this);
	m_hours->show();
	m_hours->raise();
	m_hours->activateWindow();
}

void SchedulerProjectsPage::selectProject(const QString& id) {
	const QString key = SchedulerAccounting::key(id);
	SchedulerFilterField *filter = findChild<SchedulerFilterField *>("SchedulerProjectsFilter");
	// a project the filter hides can not be selected
	if (filter && m_accounting->project(key) && !m_table->shownKeys().contains(key)) filter->clear();
	m_table->selectKey(key);
}

void SchedulerProjectsPage::giveHours(const QString& id) {
	selectProject(id);
	if (!m_accounting->project(id)) newProject(id);
	else m_table->editField(SchedulerAccounting::key(id), SchedulerAccountsModel::Hours);
}

void SchedulerProjectsPage::newProject(const QString& id) {
	m_buttons->newProject(id);
}
