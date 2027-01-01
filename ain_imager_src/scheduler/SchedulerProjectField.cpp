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
#include "SchedulerProjectField.h"
#include "SchedulerAccounting.h"
#include "SchedulerHours.h"
#include "widget_state.h"

#include <QAbstractItemView>
#include <QCompleter>
#include <QEvent>
#include <QLineEdit>
#include <QPainter>
#include <QScrollBar>
#include <QStyledItemDelegate>

static const int ROWS = 12;	// of the list without scrolling
static const int MARGIN = 6;
static const int GAP = 14;	// between the columns

// --- the projects

void SchedulerProjectList::setAccounting(SchedulerAccounting *accounting) {
	m_accounting = accounting;
	reload();
}

void SchedulerProjectList::reload() {
	beginResetModel();
	m_keys = m_accounting ? m_accounting->projects().keys().toVector() : QVector<QString>();
	endResetModel();
}

void SchedulerProjectList::refresh() {
	if (!m_keys.isEmpty()) emit dataChanged(index(0), index(m_keys.size() - 1));
}

int SchedulerProjectList::rowOf(const QString& project) const {
	return m_keys.indexOf(SchedulerAccounting::key(project));
}

int SchedulerProjectList::rowCount(const QModelIndex& parent) const {
	return parent.isValid() ? 0 : m_keys.size();
}

QVariant SchedulerProjectList::data(const QModelIndex& index, int role) const {
	if (!index.isValid() || index.row() >= m_keys.size() || !m_accounting) return QVariant();
	const SchedulerProject *project = m_accounting->project(m_keys[index.row()]);
	if (!project) return QVariant();
	const bool no_time = !project->allocated || project->left <= 0;
	switch (role) {
		case Qt::DisplayRole:
		case Qt::EditRole: return project->id;
		case Qt::ToolTipRole:
		case TitleRole: return project->title;
		case SearchRole: return project->id + " " + project->title;
		case TimeRole:
			if (!m_accounting->isEnabled()) return QString();
			return !project->allocated ? QString("no hours") : no_time ? QString("no time left") : SchedulerHours::text(project->left) + " left";
		case NoTimeRole: return no_time;
	}
	return QVariant();
}

// --- the list

/* the typed text is searched in the ID and the title, the field gets the ID */
class SchedulerProjectCompleter : public QCompleter {
public:
	using QCompleter::QCompleter;
	QString pathFromIndex(const QModelIndex& index) const override { return index.data(Qt::DisplayRole).toString(); }
};

/* a project in the list: its ID, its title and the time it has left */
class SchedulerProjectDelegate : public QStyledItemDelegate {
public:
	using QStyledItemDelegate::QStyledItemDelegate;

	int id_width = 0;

	QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex&) const override {
		// the width is that of the list
		return QSize(1, option.fontMetrics.height() + 8);
	}

	void paint(QPainter *painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
		static const QColor background(0x27, 0x27, 0x27), selected(0x51, 0x51, 0x51), text(0xf0, 0xf0, 0xf0), dim(0xb0, 0xb0, 0xb0);
		painter->save();
		painter->setFont(option.font);
		painter->fillRect(option.rect, option.state & (QStyle::State_Selected | QStyle::State_MouseOver) ? selected : background);
		QRect rect = option.rect.adjusted(MARGIN, 0, -MARGIN, 0);
		painter->setPen(text);
		painter->drawText(rect, Qt::AlignVCenter | Qt::AlignLeft, index.data(Qt::DisplayRole).toString());
		const QString time = index.data(SchedulerProjectList::TimeRole).toString();
		if (!time.isEmpty()) {
			painter->setPen(index.data(SchedulerProjectList::NoTimeRole).toBool() ? STATE_BUSY_TEXT : dim);
			painter->drawText(rect, Qt::AlignVCenter | Qt::AlignRight, time);
			rect.setRight(rect.right() - option.fontMetrics.horizontalAdvance(time) - GAP);
		}
		rect.setLeft(rect.left() + id_width + GAP);
		painter->setPen(dim);
		painter->drawText(rect, Qt::AlignVCenter | Qt::AlignLeft, option.fontMetrics.elidedText(index.data(SchedulerProjectList::TitleRole).toString(), Qt::ElideRight, rect.width()));
		painter->restore();
	}
};

// --- the field

SchedulerProjectField::SchedulerProjectField(QWidget *parent) : QComboBox(parent) {
	// the combo box has no items: its arrow and the typing show the same list, that of the completer
	setEditable(true);
	setInsertPolicy(QComboBox::NoInsert);
	m_projects = new SchedulerProjectList(this);
	m_completer = new SchedulerProjectCompleter(this);
	m_completer->setModel(m_projects);
	m_completer->setCompletionRole(SchedulerProjectList::SearchRole);
	m_completer->setFilterMode(Qt::MatchContains);
	m_completer->setCaseSensitivity(Qt::CaseInsensitive);
	m_completer->setMaxVisibleItems(ROWS);
	QAbstractItemView *list = m_completer->popup();
	list->setObjectName("SchedulerProjectList");
	list->setStyleSheet("QAbstractItemView { background-color: #272727; border: 1px solid #404040; border-radius: 0px; padding: 0px; }");
	list->setItemDelegate(new SchedulerProjectDelegate(list));
	list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	list->installEventFilter(this);
	lineEdit()->setCompleter(m_completer);
	m_completer->setWidget(this);
	connect(lineEdit(), &QLineEdit::textEdited, this, &SchedulerProjectField::fitList);
	connect(lineEdit(), &QLineEdit::textChanged, this, &SchedulerProjectField::changed);
}

void SchedulerProjectField::setAccounting(SchedulerAccounting *accounting) {
	if (m_accounting) m_accounting->disconnect(this);
	m_accounting = accounting;
	m_projects->setAccounting(accounting);
	if (accounting) {
		connect(accounting, &SchedulerAccounting::changed, this, [this](const SchedulerAccountingChange& change) {
			// the times alone do not take the selection of a list that is open
			if ((change.what & SchedulerAccountingChange::List) || !m_completer->popup()->isVisible()) m_projects->reload();
			else m_projects->refresh();
			if (change.what & (SchedulerAccountingChange::List | SchedulerAccountingChange::Mode)) emit changed();
		});
	}
	emit changed();
}

void SchedulerProjectField::setProject(const QString& project) {
	lineEdit()->setText(project.trimmed());
}

bool SchedulerProjectField::isRequired() const {
	return m_accounting && m_accounting->isEnabled();
}

bool SchedulerProjectField::isUnknown() const {
	return isRequired() && !project().isEmpty() && !m_accounting->project(project()) && !m_completer->popup()->isVisible();
}

void SchedulerProjectField::showPopup() {
	if (m_projects->rowCount() == 0) return;
	fitList();
	m_completer->setWidget(this);
	m_completer->setCompletionPrefix(QString());
	m_completer->complete();
	const int row = m_projects->rowOf(project());
	if (row >= 0) m_completer->popup()->scrollTo(m_completer->completionModel()->index(row, 0), QAbstractItemView::PositionAtCenter);
}

/* as wide as all projects need, not only the ones found, so it stays the same while typing */
void SchedulerProjectField::fitList() {
	QAbstractItemView *list = m_completer->popup();
	const QFontMetrics metrics = list->fontMetrics();
	int id_width = 0, title_width = 0, time_width = 0;
	for (int row = 0; row < m_projects->rowCount(); row++) {
		const QModelIndex index = m_projects->index(row);
		id_width = qMax(id_width, metrics.horizontalAdvance(index.data(Qt::DisplayRole).toString()));
		title_width = qMax(title_width, metrics.horizontalAdvance(index.data(SchedulerProjectList::TitleRole).toString()));
		time_width = qMax(time_width, metrics.horizontalAdvance(index.data(SchedulerProjectList::TimeRole).toString()));
	}
	static_cast<SchedulerProjectDelegate *>(list->itemDelegate())->id_width = id_width;
	int wanted = 2 * MARGIN + id_width + GAP + title_width + GAP + time_width + 4;
	if (m_projects->rowCount() > ROWS) wanted += list->verticalScrollBar()->sizeHint().width();
	const int room = window()->width() - mapTo(window(), QPoint(0, 0)).x() - 2 * MARGIN;
	list->setMinimumWidth(qMax(width(), qMin(wanted, room)));
}

bool SchedulerProjectField::eventFilter(QObject *object, QEvent *event) {
	if (object == m_completer->popup() && (event->type() == QEvent::Show || event->type() == QEvent::Hide)) {
		// after it is shown or hidden
		QMetaObject::invokeMethod(this, "changed", Qt::QueuedConnection);
	}
	return QComboBox::eventFilter(object, event);
}
