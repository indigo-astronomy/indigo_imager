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

#include "SchedulerFilterField.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QToolButton>

SchedulerFilterField::SchedulerFilterField(const QString& name, const QString& placeholder, QWidget *parent) : QLineEdit(parent) {
	setObjectName(name);
	setPlaceholderText(placeholder);
	setMinimumWidth(200);
	// as the clear button of the steps of the sequence but smaller, inside the field on the right, while there is text
	QToolButton *clear = new QToolButton(this);
	clear->setObjectName(name + "Clear");
	clear->setText(QString::fromUtf8("\u2715"));
	clear->setFixedSize(16, 16);
	clear->setCursor(Qt::ArrowCursor);
	clear->setFocusPolicy(Qt::NoFocus);
	clear->setStyleSheet("QToolButton { border: none; background-color: #303030; font-size: 9px; color: rgb(150, 150, 150); border-radius: 8px; }");
	clear->setToolTip("Clear the filter");
	clear->hide();
	QHBoxLayout *layout = new QHBoxLayout(this);
	layout->setContentsMargins(0, 0, 4, 0);
	layout->addStretch();
	layout->addWidget(clear);
	setTextMargins(0, 0, 20, 0);
	connect(clear, &QToolButton::clicked, this, &QLineEdit::clear);
	connect(this, &QLineEdit::textChanged, clear, [clear](const QString& text) {
		clear->setVisible(!text.isEmpty());
	});
}

void SchedulerFilterField::keyPressEvent(QKeyEvent *event) {
	if (event->key() == Qt::Key_Escape && !text().isEmpty()) {
		clear();
		event->accept();
		return;
	}
	QLineEdit::keyPressEvent(event);
}
