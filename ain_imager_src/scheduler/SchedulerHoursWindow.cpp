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

#include "SchedulerHoursWindow.h"
#include "SchedulerAccounting.h"
#include "SchedulerAccountingDialogs.h"
#include "SchedulerButton.h"
#include "SchedulerFilterField.h"
#include "SchedulerProjectModels.h"
#include "SchedulerTable.h"

#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>

SchedulerHoursWindow::SchedulerHoursWindow(SchedulerAccounting *accounting, QWidget *parent) : QDialog(parent, Qt::Window), m_accounting(accounting) {
	setObjectName("SchedulerHoursWindow");
	setAttribute(Qt::WA_DeleteOnClose);
	QVBoxLayout *layout = new QVBoxLayout(this);
	SchedulerFilterField *filter = new SchedulerFilterField("SchedulerHoursFilter", "Filter by ID or title");
	filter->setToolTip("Show only the projects whose ID or title contains this text, ignoring case");
	layout->addWidget(filter);
	m_model = new SchedulerHoursModel(accounting, this);
	m_table = new SchedulerTable(m_model);
	m_table->setObjectName("SchedulerHours");
	// there is nothing to do with a project here, only with its cells
	m_table->setSelectionMode(QAbstractItemView::NoSelection);
	m_table->setStretchColumn(SchedulerHoursModel::Title);
	layout->addWidget(m_table);
	connect(filter, &QLineEdit::textChanged, m_table, &SchedulerTable::setFilter);

	QHBoxLayout *buttons = new QHBoxLayout();
	QToolButton *add = scheduler_button("SchedulerSemesterNew", ":resource/plus.png", "New semester", "Add a semester, also with the hours of another one", this);
	connect(add, &QToolButton::clicked, this, [this]() {
		(new SchedulerSemesterDialog(m_accounting, SchedulerSemesterDialog::Add, QString(), this))->open();
	});
	buttons->addWidget(add);
	m_edit = scheduler_button("SchedulerSemesterEdit", ":resource/pencil.png", "Edit semester", "Change the start and the end of a semester, end it or delete it", this);
	connect(m_edit, &QToolButton::clicked, this, [this]() {
		(new SchedulerSemesterDialog(m_accounting, SchedulerSemesterDialog::Edit, selectedSemester(), this))->open();
	});
	buttons->addWidget(m_edit);
	buttons->addStretch();
	QPushButton *close = new QPushButton("Close");
	close->setObjectName("SchedulerHoursClose");
	close->setToolTip("Close the window, the hours are saved already");
	// Enter in the table and in the filter is not a click on it
	close->setAutoDefault(false);
	connect(close, &QPushButton::clicked, this, &QWidget::close);
	buttons->addWidget(close);
	layout->addLayout(buttons);

	connect(accounting, &SchedulerAccounting::changed, this, &SchedulerHoursWindow::updateTitle);
	updateTitle();
	resize(900, 500);
	// the current semester is in sight also after many ended ones
	int column = m_model->currentColumn();
	if (column >= 0) {
		QTimer::singleShot(0, m_table, [this, column]() { m_table->scrollTo(m_table->model()->index(0, column), QAbstractItemView::PositionAtCenter); });
	}
}

void SchedulerHoursWindow::updateTitle() {
	if (!m_accounting->isAvailable()) {
		// the agent is gone
		close();
		return;
	}
	setWindowTitle(QString::fromUtf8("Semesters \u2013 ") + m_accounting->agent());
	m_edit->setEnabled(!m_accounting->semesters().isEmpty());
}

QString SchedulerHoursWindow::selectedSemester() const {
	QString semester = m_model->semesterOf(m_table->currentIndex().column());
	if (!semester.isEmpty()) return semester;
	if (const SchedulerSemester *current = m_accounting->currentSemester()) return current->name;
	return m_accounting->semesters().isEmpty() ? QString() : m_accounting->semesters().last().name;
}
