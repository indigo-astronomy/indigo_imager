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

#include "SchedulerSemesterStrip.h"
#include "SchedulerAccounting.h"
#include "SchedulerLed.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QProgressBar>
#include <QVBoxLayout>

static const char *DIM = "<span style=\"color: #8c8c8c;\">%1</span>";

static QString day(qint64 time) {
	return QLocale::c().toString(QDateTime::fromSecsSinceEpoch(time, Qt::UTC).date(), "d MMM yyyy");
}

SchedulerSemesterStrip::SchedulerSemesterStrip(SchedulerAccounting *accounting, QWidget *parent) : QWidget(parent), m_accounting(accounting) {
	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	QHBoxLayout *line = new QHBoxLayout();
	auto label = [this](const char *name) {
		QLabel *label = new QLabel(this);
		label->setObjectName(name);
		label->setTextFormat(Qt::RichText);
		return label;
	};
	m_name = label("SchedulerSemester");
	m_name->setToolTip("The current semester of the scheduler, its first and last day in UTC.\nGreen: the accounting is on. Red: it is on but no semester is current, so no task starts");
	line->addWidget(m_name, 1);
	m_left = label("SchedulerSemesterLeft");
	line->addWidget(m_left);
	layout->addLayout(line);
	m_passed = new QProgressBar(this);
	m_passed->setObjectName("SchedulerSemesterPassed");
	m_passed->setRange(0, 100);
	layout->addWidget(m_passed);
	m_next = label("SchedulerSemesterNext");
	layout->addWidget(m_next);
	connect(accounting, &SchedulerAccounting::changed, this, &SchedulerSemesterStrip::updateSemester);
	updateSemester();
}

void SchedulerSemesterStrip::showEvent(QShowEvent *event) {
	// the time went on while it was hidden
	updateSemester();
	QWidget::showEvent(event);
}

void SchedulerSemesterStrip::updateSemester() {
	const SchedulerSemester *current = m_accounting->currentSemester();
	const int light = !m_accounting->isEnabled() ? SCHEDULER_IDLE : current ? SCHEDULER_OK : SCHEDULER_ALERT;
	QString name = scheduler_led_html(light) + " ";
	if (current) {
		QString ends = day(current->start) + QString::fromUtf8(" \u2013 ") + (current->end ? day(current->end) + " UTC" : QString("open"));
		name += QString("<b>Semester %1</b> ").arg(current->name.toHtmlEscaped()) + QString(DIM).arg(ends);
	} else {
		name += "<b>No current semester</b>";
	}
	m_name->setText(name);
	const QString left = m_accounting->timeLeft();
	m_left->setText(!current ? QString() : current->end ? QString("<b>%1 left</b>").arg(left.toHtmlEscaped()) : QString());

	// an open semester has no end to come closer to
	const bool closed = current && current->end > current->start;
	int percent = 0;
	if (closed) {
		double passed = double(QDateTime::currentSecsSinceEpoch() - current->start) / (current->end - current->start);
		percent = int(qBound(0.0, passed, 1.0) * 100);
	}
	m_passed->setValue(percent);
	m_passed->setFormat(closed ? QString("%p% of the semester passed") : current ? QString("The semester has no end") : QString("No semester"));

	const SchedulerSemester *next = m_accounting->nextSemester();
	if (next) {
		int projects = m_accounting->projectsIn(next->name);
		m_next->setText(QString(DIM).arg("Next") + QString(" %1 ").arg(next->name.toHtmlEscaped()) +
			QString(DIM).arg(QString("from %1, hours given to %2 %3").arg(day(next->start)).arg(projects).arg(projects == 1 ? "project" : "projects")));
	} else if (m_accounting->semesters().isEmpty()) {
		m_next->setText(QString(DIM).arg("Add a semester in Semesters"));
	} else {
		m_next->setText(QString(DIM).arg("No next semester"));
	}
}
