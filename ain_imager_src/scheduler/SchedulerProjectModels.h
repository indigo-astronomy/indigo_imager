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

#ifndef __SCHEDULERPROJECTMODELS_H
#define __SCHEDULERPROJECTMODELS_H

#include "SchedulerTable.h"
#include "SchedulerAccounting.h"

/* The projects of the accounting, one per row, and their total. The models keep no copy of the values: the
   cells read the accounting, and only the rows that change are drawn again. A model of this kind has some
   columns with the hours of a semester, which are edited in place: the new value is shown as sent until the
   agent answers, a refused one stays in its cell until it is edited again. */
class SchedulerProjectsBaseModel : public SchedulerTableModel {
	Q_OBJECT
public:
	explicit SchedulerProjectsBaseModel(SchedulerAccounting *accounting, QObject *parent = nullptr);

	int rowCount(const QModelIndex& parent = QModelIndex()) const override;
	QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
	Qt::ItemFlags flags(const QModelIndex& index) const override;
	bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override;

	QString key(int row) const override { return m_keys.value(row); }
	int rowOf(const QString& key) const override;
	int totalRow() const override { return m_keys.isEmpty() ? -1 : m_keys.size(); }
	bool matches(int row, const QString& filter) const override;

	/* the semester whose hours a column has, empty for none */
	virtual QString semesterOf(int column) const = 0;
	/* what the cell shows of a project, for Qt::DisplayRole, SortRole, UsageRole, Qt::ToolTipRole */
	virtual QVariant value(const SchedulerProject& project, int column, int role) const = 0;
	/* the same of the total of the shown projects */
	virtual QVariant total(int column, int role) const = 0;
	virtual Qt::Alignment alignment(int column) const = 0;
	virtual bool isBold(int column) const = 0;

protected:
	SchedulerAccounting *accounting() const { return m_accounting; }
	const SchedulerProject *project(int row) const;
	/* adds up the projects that pass the filter */
	virtual void sumUp() = 0;
	template <typename Add> void forShown(Add add) const {
		for (int row = 0; row < m_keys.size(); row++) {
			const SchedulerProject *shown = project(row);
			if (shown && accepts(row)) add(*shown);
		}
	}
	/* "Total", with the count when the filter leaves some out */
	QString totalTitle() const;
	/* the columns are built again when the semesters change */
	virtual void columnsChanged() = 0;
	void filterChanged() override;

private:
	void onChanged(const SchedulerAccountingChange& change);
	void onAnswered(const QString& property, bool ok, const QString& message);
	void updateRows();
	void rowChanged(int row);

	/* a value on its way to the agent, or refused */
	struct Edit {
		int state;
		QString text;	// as typed
		QString message;
		QString property;	// the property that is answered
	};
	static QString editKey(const QString& key, const QString& semester) { return key + ' ' + semester; }

	SchedulerAccounting *m_accounting;
	QStringList m_keys;	// in order
	QHash<QString, Edit> m_edits;
};

/* The accounts of the projects in the current semester: the table of the Projects tab. */
class SchedulerAccountsModel : public SchedulerProjectsBaseModel {
	Q_OBJECT
public:
	enum Column { Id, Title, Hours, Used, Planned, Left, Tasks, Use, ColumnCount };

	explicit SchedulerAccountsModel(SchedulerAccounting *accounting, QObject *parent = nullptr);

	int columnCount(const QModelIndex& parent = QModelIndex()) const override { return parent.isValid() ? 0 : int(ColumnCount); }
	QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

	QString semesterOf(int column) const override;
	QVariant value(const SchedulerProject& project, int column, int role) const override;
	QVariant total(int column, int role) const override;
	Qt::Alignment alignment(int column) const override;
	bool isBold(int column) const override { return column == Id || column == Left; }

protected:
	void sumUp() override;
	void columnsChanged() override {}

private:
	SchedulerProject m_total;
};

/* The hours of the projects in every semester: the table of the window with the semesters. */
class SchedulerHoursModel : public SchedulerProjectsBaseModel {
	Q_OBJECT
public:
	enum Column { Id, Title, FirstSemester };

	explicit SchedulerHoursModel(SchedulerAccounting *accounting, QObject *parent = nullptr);

	int columnCount(const QModelIndex& parent = QModelIndex()) const override { return parent.isValid() ? 0 : FirstSemester + m_columns.size(); }
	QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
	/* the column of the current semester, -1 for none */
	int currentColumn() const;

	QString semesterOf(int column) const override;
	QVariant value(const SchedulerProject& project, int column, int role) const override;
	QVariant total(int column, int role) const override;
	Qt::Alignment alignment(int column) const override;
	bool isBold(int column) const override { return column == Id; }

protected:
	void sumUp() override;
	void columnsChanged() override;

private:
	struct SemesterColumn {
		QString name;
		QString detail;	// "ended 31 Jul", "now, to 31 Jan", "from 1 Feb"
		int look;
		qint64 total;
	};
	QVector<SemesterColumn> m_columns;
};

/* "31 Jan", with the year when it is not the one of now */
QString scheduler_day_text(qint64 time, qint64 now);

#endif // __SCHEDULERPROJECTMODELS_H
