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

#ifndef __SCHEDULERTABLE_H
#define __SCHEDULERTABLE_H

#include <QAbstractTableModel>
#include <QTableView>
#include <QTimer>

/* The base of the models a SchedulerTable shows. Each row has a key, which keeps the selection when the rows
   change, and the last row may be a total of the rows that pass the filter. */
class SchedulerTableModel : public QAbstractTableModel {
	Q_OBJECT
public:
	enum Role {
		SortRole = Qt::UserRole,	// what the rows are sorted by, the displayed text without it
		UsageRole,	// a SchedulerUsage drawn as a bar in place of the text
		FieldRole,	// true for a cell drawn as a field, it can be edited
		EditStateRole,	// EditState of a field
		LookRole	// Look of a column, by its cells and its header
	};
	enum EditState { Settled, Sent, Refused };
	enum Look { Plain, Marked, Faded };

	using QAbstractTableModel::QAbstractTableModel;

	virtual QString key(int row) const = 0;
	virtual int rowOf(const QString& key) const = 0;
	/* the row of the totals, -1 for none; it stays last however the rows are sorted */
	virtual int totalRow() const { return -1; }
	/* the texts a row is found by */
	virtual bool matches(int row, const QString& filter) const = 0;

	QString filter() const { return m_filter; }
	void setFilter(const QString& filter);
	bool accepts(int row) const { return row == totalRow() || m_filter.isEmpty() || matches(row, m_filter); }

signals:
	/* a value the user typed was refused, the view tells why at the cell */
	void refused(const QModelIndex& index, const QString& message);

protected:
	/* the totals follow the filter */
	virtual void filterChanged() {}

private:
	QString m_filter;
};

class SchedulerTableProxy;

/* A table with striped rows, headers that sort, a mark on the selected row, a total that stays last, bars and
   fields that are edited in place. What it shows is up to its model. */
class SchedulerTable : public QTableView {
	Q_OBJECT
public:
	explicit SchedulerTable(SchedulerTableModel *model, QWidget *parent = nullptr);

	SchedulerTableModel *tableModel() const { return m_model; }
	/* the key of the selected row, empty for none */
	QString selectedKey() const { return m_selected; }
	void selectKey(const QString& key);
	void setFilter(const QString& filter);
	/* starts to edit a field of a row, false when it is not shown or can not be edited */
	bool editField(const QString& key, int column);
	/* the column that takes the width the others leave, at least MIN_STRETCH_WIDTH; the others are as wide as
	   their cells */
	void setStretchColumn(int column);
	static const int MIN_STRETCH_WIDTH = 120;
	/* the rows as they are shown, without the total */
	QStringList shownKeys() const;
	/* the index in the view of a cell of the model */
	QModelIndex viewIndex(const QModelIndex& index) const;

	QSize sizeHint() const override { return QSize(600, 300); }

signals:
	/* empty for no selection */
	void keySelected(const QString& key);
	void keyActivated(const QString& key);

protected:
	void keyPressEvent(QKeyEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void currentChanged(const QModelIndex& current, const QModelIndex& previous) override;
	void rowsAboutToBeRemoved(const QModelIndex& parent, int start, int end) override;
	void resizeEvent(QResizeEvent *event) override;

private:
	void fitColumns();
	void stretchColumn();
	void restoreSelection();
	void setSelectedKey(const QString& key);
	void showRefusal(const QModelIndex& index, const QString& message);

	SchedulerTableModel *m_model;
	SchedulerTableProxy *m_proxy;
	QString m_selected;
	// the rows change, the selection the user made is kept
	bool m_rebuilding = false;
	int m_stretch = -1;
	// the columns fitted since the rows were built, the others have the width Qt gives them
	int m_fitted = 0;
	// the widths follow the cells once after a burst of changes
	QTimer m_fit;
};

#endif // __SCHEDULERTABLE_H
