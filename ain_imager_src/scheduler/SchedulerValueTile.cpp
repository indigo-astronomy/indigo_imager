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

#include "SchedulerValueTile.h"

#include <QGridLayout>
#include <QLabel>
#include <QStyle>
#include <QVariant>

SchedulerValueTile::SchedulerValueTile(const QString& name, QWidget *parent) : QFrame(parent) {
	setObjectName(name);
	// the style of Ain gives each label the background of the window
	setStyleSheet(
		"SchedulerValueTile { background-color: #2b2b2b; border: 1px solid #3c3c3c; border-radius: 4px; }"
		"SchedulerValueTile QLabel { background-color: transparent; border: none; padding: 0px; color: #8c8c8c; }"
		"SchedulerValueTile QLabel[value=\"true\"] { color: #f0f0f0; }"
		"SchedulerValueTile[state=\"faded\"] QLabel[value=\"true\"] { color: #8c8c8c; }"
		"SchedulerValueTile[state=\"wrong\"] { border-color: #a83232; }"
		"SchedulerValueTile[state=\"wrong\"] QLabel[value=\"true\"], SchedulerValueTile[state=\"wrong\"] QLabel[side=\"true\"] { color: #e64545; }"
		"SchedulerValueTile QLabel[value=\"true\"]:disabled { color: #787878; }"
	);
	QGridLayout *layout = new QGridLayout(this);
	layout->setContentsMargins(9, 6, 9, 6);
	layout->setHorizontalSpacing(4);
	layout->setVerticalSpacing(2);
	layout->setColumnStretch(0, 1);
	auto add = [&](const char *part, int row, int column) {
		QLabel *label = new QLabel(this);
		label->setObjectName(name + part);
		label->setTextFormat(Qt::PlainText);
		layout->addWidget(label, row, column, (column ? Qt::AlignRight : Qt::AlignLeft) | (row ? Qt::AlignBottom : Qt::AlignVCenter));
		return label;
	};
	m_title = add("Title", 0, 0);
	m_note = add("Note", 0, 1);
	m_value = add("Value", 1, 0);
	m_before = add("Before", 1, 1);
	m_value->setProperty("value", true);
	m_before->setProperty("side", true);
	setProperty("state", "normal");
	QFont large = font();
	large.setPointSizeF(large.pointSizeF() * 1.5);
	large.setBold(true);
	m_value->setFont(large);
}

void SchedulerValueTile::setTitle(const QString& title, const QString& note) {
	m_title->setText(title);
	m_note->setText(note);
}

void SchedulerValueTile::setValue(const QString& value, const QString& before) {
	showValue(value, before.isEmpty() ? QString() : "now " + before, "normal");
}

void SchedulerValueTile::setWrong(const QString& value, const QString& problem) {
	showValue(value, problem, "wrong");
}

void SchedulerValueTile::setFaded(const QString& value) {
	showValue(value, QString(), "faded");
}

void SchedulerValueTile::showValue(const QString& value, const QString& side, const char *state) {
	m_value->setText(value);
	m_before->setText(side);
	if (property("state").toString() == state) return;
	setProperty("state", state);
	// the style looks at a property only when it is told to
	for (QWidget *widget : { static_cast<QWidget *>(this), static_cast<QWidget *>(m_value), static_cast<QWidget *>(m_before) }) {
		widget->style()->unpolish(widget);
		widget->style()->polish(widget);
	}
}
