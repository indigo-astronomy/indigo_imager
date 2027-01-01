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

#include "SchedulerTable.h"
#include "SchedulerUsageBar.h"
#include "widget_state.h"

#include <QApplication>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QSortFilterProxyModel>
#include <QStyledItemDelegate>
#include <QToolTip>

// the selected row, as the selected card of the task list, and a marked column
static const QColor SELECTED_MARK(0x8b, 0xb9, 0xfe);
static const QColor MARKED_TINT(0x4a, 0x86, 0xd8, 46);
static const QColor FIELD_BORDER(0x45, 0x45, 0x45);
static const QColor HEADER(0x34, 0x34, 0x34);
static const QColor HEADER_SORTED(0x48, 0x48, 0x48);
static const int MARK_WIDTH = 3;
static const int PADDING = 8;
// the length of a usage bar
static const int USAGE_WIDTH = 102;

void SchedulerTableModel::setFilter(const QString& filter) {
	QString text = filter.trimmed();
	if (text == m_filter) return;
	m_filter = text;
	filterChanged();
}

// MARK: The order and the filter of the rows

class SchedulerTableProxy : public QSortFilterProxyModel {
public:
	SchedulerTableProxy(SchedulerTableModel *model, QObject *parent) : QSortFilterProxyModel(parent), m_model(model) {
		setSourceModel(model);
	}

	void filterAgain() {
		invalidateFilter();
	}

protected:
	bool filterAcceptsRow(int row, const QModelIndex&) const override {
		return m_model->accepts(row);
	}

	bool lessThan(const QModelIndex& a, const QModelIndex& b) const override {
		// the total is last in both orders
		int total = m_model->totalRow();
		if (a.row() == total || b.row() == total) return (a.row() == total) == (sortOrder() == Qt::DescendingOrder);
		int order = compare(a, b);
		// rows with the same value stay in the order of the model, in both orders
		return order != 0 ? order < 0 : (a.row() < b.row()) == (sortOrder() == Qt::AscendingOrder);
	}

private:
	static int compare(const QModelIndex& a, const QModelIndex& b) {
		QVariant x = a.data(SchedulerTableModel::SortRole), y = b.data(SchedulerTableModel::SortRole);
		if (!x.isValid() || !y.isValid() || x.type() == QVariant::String) {
			return (x.isValid() ? x : a.data()).toString().compare((y.isValid() ? y : b.data()).toString(), Qt::CaseInsensitive);
		}
		double difference = x.toDouble() - y.toDouble();
		return difference < 0 ? -1 : difference > 0 ? 1 : 0;
	}

	SchedulerTableModel *m_model;
};

// MARK: The cells

class SchedulerTableDelegate : public QStyledItemDelegate {
public:
	explicit SchedulerTableDelegate(SchedulerTable *table) : QStyledItemDelegate(table), m_table(table) {
	}

	QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
		QFontMetrics metrics(font(option, index));
		if (index.data(SchedulerTableModel::UsageRole).isValid()) return QSize(USAGE_WIDTH + 2 * PADDING, metrics.height() + 14);
		// the advance is rounded, a text of exactly the width would be cut
		int width = metrics.horizontalAdvance(index.data().toString()) + 2 * PADDING + 4;
		if (index.data(SchedulerTableModel::FieldRole).toBool()) width = qMax(width, metrics.horizontalAdvance("0000h00")) + 2 * PADDING;
		return QSize(width, metrics.height() + 14);
	}

	void paint(QPainter *painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
		painter->save();
		const bool total = isTotal(index);
		const bool enabled = option.state & QStyle::State_Enabled;
		const auto look = SchedulerTableModel::Look(index.data(SchedulerTableModel::LookRole).toInt());
		const QPalette& palette = option.palette;
		QColor background = palette.color(QPalette::Base);
		if (!total && index.row() % 2 == 0) background = background.lightness() < 128 ? background.lighter(130) : background.darker(105);
		painter->fillRect(option.rect, background);
		if (look == SchedulerTableModel::Marked) painter->fillRect(option.rect, MARKED_TINT);

		QColor text = palette.color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::Text);
		QColor dim = text;
		dim.setAlpha(140);
		if (total) {
			QColor rule = text;
			rule.setAlpha(90);
			painter->fillRect(QRect(option.rect.left(), option.rect.top(), option.rect.width(), 1), rule);
		} else if (index.column() == 0 && (option.state & QStyle::State_Selected)) {
			painter->fillRect(QRect(option.rect.left(), option.rect.top(), MARK_WIDTH, option.rect.height()), SELECTED_MARK);
		}

		QRect content = option.rect.adjusted(PADDING, 0, -PADDING, 0);
		QVariant usage = index.data(SchedulerTableModel::UsageRole);
		if (usage.isValid()) {
			SchedulerUsage use = usage.value<SchedulerUsage>();
			if (use.allocated) {
				use.paint(painter, QRectF(content.left(), content.center().y() - 3.5, content.width(), 9));
				painter->restore();
				return;
			}
		}
		QColor color = look == SchedulerTableModel::Faded ? dim : text;
		if (index.data(SchedulerTableModel::FieldRole).toBool()) {
			const int state = index.data(SchedulerTableModel::EditStateRole).toInt();
			const bool refused = state == SchedulerTableModel::Refused, sent = state == SchedulerTableModel::Sent;
			QRect box = fieldRect(option.rect);
			painter->setRenderHint(QPainter::Antialiasing, true);
			// the current cell, what is typed goes in it
			const bool current = option.state & QStyle::State_HasFocus;
			painter->setPen(refused ? STATE_ALERT_TEXT : sent ? STATE_BUSY_TEXT : current ? SELECTED_MARK : FIELD_BORDER);
			painter->setBrush(refused ? STATE_ALERT_BACKGROUND : sent ? STATE_BUSY_BACKGROUND : palette.color(QPalette::Base));
			painter->drawRoundedRect(QRectF(box).adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
			painter->setRenderHint(QPainter::Antialiasing, false);
			content = box.adjusted(PADDING, 0, -PADDING, 0);
		}
		QString shown = index.data().toString();
		// no value
		if (shown.isEmpty() || shown == QString(QChar(0x2013))) color = dim;
		QFont cell_font = font(option, index);
		painter->setFont(cell_font);
		painter->setPen(color);
		Qt::Alignment alignment(index.data(Qt::TextAlignmentRole).toInt());
		painter->drawText(content, int(alignment | Qt::AlignVCenter), QFontMetrics(cell_font).elidedText(shown, Qt::ElideRight, content.width()));
		painter->restore();
	}

	QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem&, const QModelIndex&) const override {
		QLineEdit *edit = new QLineEdit(parent);
		edit->setObjectName("SchedulerTableEditor");
		edit->setAlignment(Qt::AlignRight);
		// the field of the cell is as high as the row allows, not as the style likes a line edit
		edit->setStyleSheet("QLineEdit { min-height: 0px; padding: 0px 6px; }");
		return edit;
	}

	void setEditorData(QWidget *editor, const QModelIndex& index) const override {
		QLineEdit *edit = static_cast<QLineEdit *>(editor);
		// a new value of the agent does not take away what the user types
		if (edit->isModified()) return;
		edit->setText(index.data(Qt::EditRole).toString());
		edit->selectAll();
	}

	void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex& index) const override {
		QLineEdit *edit = static_cast<QLineEdit *>(editor);
		if (edit->isModified()) model->setData(index, edit->text(), Qt::EditRole);
	}

	void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem& option, const QModelIndex&) const override {
		editor->setGeometry(fieldRect(option.rect));
	}

private:
	static QRect fieldRect(const QRect& cell) {
		return cell.adjusted(PADDING / 2, 3, -PADDING / 2, -3);
	}

	bool isTotal(const QModelIndex& index) const {
		return static_cast<const SchedulerTableProxy *>(index.model())->mapToSource(index).row() == m_table->tableModel()->totalRow();
	}

	static QFont font(const QStyleOptionViewItem& option, const QModelIndex& index) {
		QVariant font = index.data(Qt::FontRole);
		return font.isValid() ? font.value<QFont>().resolve(option.font) : option.font;
	}

	SchedulerTable *m_table;
};

/* the header: titles of one or two lines, the second one, the detail, in grey; a marked column is tinted as its cells */
class SchedulerTableHeader : public QHeaderView {
public:
	explicit SchedulerTableHeader(QWidget *parent) : QHeaderView(Qt::Horizontal, parent) {
		setSectionsClickable(true);
		setHighlightSections(false);
		setSortIndicatorShown(true);
	}

protected:
	QSize sectionSizeFromContents(int section) const override {
		QStringList lines = title(section);
		QFontMetrics metrics(font());
		int width = 0;
		for (const QString& line : lines) width = qMax(width, metrics.horizontalAdvance(line));
		return QSize(width + metrics.horizontalAdvance(" \u25b4") + 2 * PADDING, lines.size() * metrics.height() + 10);
	}

	void paintSection(QPainter *painter, const QRect& rect, int section) const override {
		painter->save();
		const bool sorted = isSortIndicatorShown() && sortIndicatorSection() == section;
		const QColor base = palette().color(QPalette::Base);
		const bool dark = base.lightness() < 128;
		painter->fillRect(rect, dark ? sorted ? HEADER_SORTED : HEADER : base.darker(sorted ? 125 : 112));
		const int look = model()->headerData(section, Qt::Horizontal, SchedulerTableModel::LookRole).toInt();
		if (look == SchedulerTableModel::Marked) painter->fillRect(rect, MARKED_TINT);
		QColor text = palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::Text);
		QColor dim = text;
		dim.setAlpha(160);
		painter->fillRect(QRect(rect.left(), rect.bottom(), rect.width(), 1), QColor(dim.red(), dim.green(), dim.blue(), 60));
		QStringList lines = title(section);
		if (sorted) lines[0] += sortIndicatorOrder() == Qt::AscendingOrder ? QString::fromUtf8(" \u25b4") : QString::fromUtf8(" \u25be");
		QFontMetrics metrics(font());
		int alignment = model()->headerData(section, Qt::Horizontal, Qt::TextAlignmentRole).toInt();
		QRect line(rect.left() + PADDING, rect.top() + 5, rect.width() - 2 * PADDING, metrics.height());
		for (int i = 0; i < lines.size(); i++) {
			painter->setPen(i > 0 || look == SchedulerTableModel::Faded ? dim : text);
			painter->drawText(line, alignment | Qt::AlignVCenter, metrics.elidedText(lines[i], Qt::ElideRight, line.width()));
			line.translate(0, metrics.height());
		}
		painter->restore();
	}

private:
	QStringList title(int section) const {
		return model()->headerData(section, Qt::Horizontal).toString().split('\n');
	}
};

// MARK: The table

SchedulerTable::SchedulerTable(SchedulerTableModel *model, QWidget *parent) : QTableView(parent), m_model(model), m_proxy(new SchedulerTableProxy(model, this)) {
	// the style takes the frame of a list in a tab away, Ain draws it as for the object list
	setStyleSheet("QTableView {border: 1px solid #404040;}");
	setHorizontalHeader(new SchedulerTableHeader(this));
	setItemDelegate(new SchedulerTableDelegate(this));
	setModel(m_proxy);
	setShowGrid(false);
	setSelectionBehavior(QAbstractItemView::SelectRows);
	setSelectionMode(QAbstractItemView::SingleSelection);
	setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed | QAbstractItemView::SelectedClicked);
	setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
	setWordWrap(false);
	setTabKeyNavigation(false);
	// all rows have one height: the table does not measure each of them
	verticalHeader()->hide();
	verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
	verticalHeader()->setMinimumSectionSize(10);
	verticalHeader()->setDefaultSectionSize(fontMetrics().height() + 14);
	// the widths are measured on the rows in sight and a few more
	horizontalHeader()->setResizeContentsPrecision(50);
	horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
	horizontalHeader()->setMinimumSectionSize(30);
	m_fit.setSingleShot(true);
	connect(&m_fit, &QTimer::timeout, this, &SchedulerTable::fitColumns);
	setSortingEnabled(true);
	sortByColumn(0, Qt::AscendingOrder);

	// the selection follows its key when the rows are built again
	connect(m_model, &QAbstractItemModel::modelAboutToBeReset, this, [this]() { m_rebuilding = true; });
	connect(m_proxy, &QAbstractItemModel::modelReset, this, [this]() { m_rebuilding = false; restoreSelection(); });
	connect(m_proxy, &QAbstractItemModel::rowsRemoved, this, [this]() { m_rebuilding = false; restoreSelection(); }, Qt::QueuedConnection);
	connect(m_proxy, &QAbstractItemModel::rowsInserted, this, &SchedulerTable::restoreSelection, Qt::QueuedConnection);
	auto fit = [this]() { if (!m_fit.isActive()) m_fit.start(0); };
	connect(m_proxy, &QAbstractItemModel::modelReset, this, [this, fit]() { m_fitted = 0; fit(); });
	connect(m_proxy, &QAbstractItemModel::rowsInserted, this, fit);
	connect(m_proxy, &QAbstractItemModel::dataChanged, this, fit);
	fit();
	connect(m_model, &SchedulerTableModel::refused, this, &SchedulerTable::showRefusal);
	connect(this, &QTableView::doubleClicked, this, [this](const QModelIndex& index) {
		// a double click on a field edits it
		if (!(index.flags() & Qt::ItemIsEditable) && !m_selected.isEmpty()) emit keyActivated(m_selected);
	});
}

void SchedulerTable::setStretchColumn(int column) {
	m_stretch = column;
	fitColumns();
}

void SchedulerTable::fitColumns() {
	QHeaderView *header = horizontalHeader();
	for (int i = 0; i < header->count(); i++) {
		if (i == m_stretch) continue;
		int width = qMax(sizeHintForColumn(i), header->sectionSizeHint(i));
		// a width that shrinks a little would move the columns with every value
		if (i >= m_fitted || width > header->sectionSize(i) || width < header->sectionSize(i) - 40) header->resizeSection(i, width);
	}
	m_fitted = header->count();
	stretchColumn();
}

void SchedulerTable::stretchColumn() {
	QHeaderView *header = horizontalHeader();
	if (m_stretch < 0 || m_stretch >= header->count()) return;
	int others = header->length() - header->sectionSize(m_stretch);
	header->resizeSection(m_stretch, qMax(int(MIN_STRETCH_WIDTH), viewport()->width() - others));
}

void SchedulerTable::resizeEvent(QResizeEvent *event) {
	QTableView::resizeEvent(event);
	stretchColumn();
}

/* the view makes another row current in place of a removed one, the user did not select it */
void SchedulerTable::rowsAboutToBeRemoved(const QModelIndex& parent, int start, int end) {
	m_rebuilding = true;
	QTableView::rowsAboutToBeRemoved(parent, start, end);
}

void SchedulerTable::setSelectedKey(const QString& key) {
	if (key == m_selected) return;
	m_selected = key;
	emit keySelected(key);
}

void SchedulerTable::currentChanged(const QModelIndex& current, const QModelIndex& previous) {
	QTableView::currentChanged(current, previous);
	if (m_rebuilding) return;
	int row = current.isValid() ? m_proxy->mapToSource(current).row() : -1;
	setSelectedKey(row < 0 || row == m_model->totalRow() ? QString() : m_model->key(row));
}

/* a selected row that is not shown any more is no longer selected */
void SchedulerTable::restoreSelection() {
	QModelIndex current = currentIndex();
	int current_row = current.isValid() ? m_proxy->mapToSource(current).row() : -1;
	if (!m_selected.isEmpty() && current_row >= 0 && m_model->key(current_row) == m_selected) return;
	if (m_selected.isEmpty() && !current.isValid()) return;
	selectKey(m_selected);
}

void SchedulerTable::selectKey(const QString& key) {
	m_rebuilding = false;
	int row = key.isEmpty() ? -1 : m_model->rowOf(key);
	QModelIndex index = row < 0 ? QModelIndex() : m_proxy->mapFromSource(m_model->index(row, 0));
	if (index.isValid()) {
		setCurrentIndex(index);
		scrollTo(index);
	} else {
		selectionModel()->clear();
		setSelectedKey(QString());
	}
}

void SchedulerTable::setFilter(const QString& filter) {
	m_model->setFilter(filter);
	m_proxy->filterAgain();
	if (!m_selected.isEmpty() && currentIndex().isValid()) scrollTo(currentIndex());
}

bool SchedulerTable::editField(const QString& key, int column) {
	selectKey(key);
	int row = m_model->rowOf(key);
	QModelIndex index = row < 0 ? QModelIndex() : viewIndex(m_model->index(row, column));
	if (!index.isValid() || !(index.flags() & Qt::ItemIsEditable)) return false;
	setCurrentIndex(index);
	scrollTo(index);
	setFocus();
	edit(index);
	return true;
}

QStringList SchedulerTable::shownKeys() const {
	QStringList keys;
	for (int i = 0; i < m_proxy->rowCount(); i++) {
		int row = m_proxy->mapToSource(m_proxy->index(i, 0)).row();
		if (row != m_model->totalRow()) keys.append(m_model->key(row));
	}
	return keys;
}

QModelIndex SchedulerTable::viewIndex(const QModelIndex& index) const {
	return m_proxy->mapFromSource(index);
}

void SchedulerTable::showRefusal(const QModelIndex& index, const QString& message) {
	QRect cell = visualRect(viewIndex(index));
	if (isVisible() && cell.isValid()) {
		QToolTip::showText(viewport()->mapToGlobal(cell.bottomLeft()), message, viewport(), cell, 10000);
	}
}

void SchedulerTable::keyPressEvent(QKeyEvent *event) {
	if (event->key() == Qt::Key_Escape && !m_selected.isEmpty()) {
		selectKey(QString());
		return;
	}
	if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && state() != QAbstractItemView::EditingState && currentIndex().isValid()) {
		if (currentIndex().flags() & Qt::ItemIsEditable) edit(currentIndex());
		else if (!m_selected.isEmpty()) emit keyActivated(m_selected);
		return;
	}
	QTableView::keyPressEvent(event);
}

void SchedulerTable::mousePressEvent(QMouseEvent *event) {
	// a click on the empty space clears the selection, as in the task list
	if (event->button() == Qt::LeftButton && !indexAt(event->pos()).isValid()) selectKey(QString());
	QTableView::mousePressEvent(event);
}
