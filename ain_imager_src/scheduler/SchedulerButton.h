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

#ifndef __SCHEDULERBUTTON_H
#define __SCHEDULERBUTTON_H

#include <QHash>
#include <QIcon>
#include <QToolButton>

/* One icon for the buttons of all windows: Qt keeps the greyed picture of every new icon in its cache. The icons
   are never deleted, they may not be after the application. */
inline const QIcon& scheduler_icon(const QString& file) {
	static QHash<QString, QIcon> *icons = new QHash<QString, QIcon>();
	auto icon = icons->find(file);
	if (icon == icons->end()) icon = icons->insert(file, QIcon(file));
	return icon.value();
}

/* A button under a list, with an icon, a text or both. */
inline QToolButton *scheduler_button(const char *name, const QString& icon, const QString& text, const QString& tooltip, QWidget *parent) {
	QToolButton *button = new QToolButton(parent);
	button->setObjectName(name);
	button->setText(text);
	if (!icon.isEmpty()) button->setIcon(scheduler_icon(icon));
	button->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : icon.isEmpty() ? Qt::ToolButtonTextOnly : Qt::ToolButtonTextBesideIcon);
	button->setToolTip(tooltip);
	return button;
}

#endif // __SCHEDULERBUTTON_H
