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

#include "SchedulerProjectModels.h"
#include "SchedulerHours.h"
#include "SchedulerUsageBar.h"

#include <QFont>
#include <QLocale>
#include <algorithm>

static const QString NONE = QString(QChar(0x2013));

QString scheduler_day_text(qint64 time, qint64 now) {
	QDate day = QDateTime::fromSecsSinceEpoch(time, Qt::UTC).date();
	bool same_year = day.year() == QDateTime::fromSecsSinceEpoch(now, Qt::UTC).date().year();
	return QLocale::c().toString(day, same_year ? "d MMM" : "d MMM yyyy");
}

// MARK: The rows

SchedulerProjectsBaseModel::SchedulerProjectsBaseModel(SchedulerAccounting *accounting, QObject *parent) : SchedulerTableModel(parent), m_accounting(accounting) {
	m_keys = accounting->projects().keys();
	connect(accounting, &SchedulerAccounting::changed, this, &SchedulerProjectsBaseModel::onChanged);
	connect(accounting, &SchedulerAccounting::answered, this, &SchedulerProjectsBaseModel::onAnswered);
}

const SchedulerProject *SchedulerProjectsBaseModel::project(int row) const {
	// the keys are in small letters already
	auto found = m_accounting->projects().constFind(m_keys.value(row));
	return found == m_accounting->projects().constEnd() ? nullptr : &found.value();
}

int SchedulerProjectsBaseModel::rowCount(const QModelIndex& parent) const {
	return parent.isValid() || m_keys.isEmpty() ? 0 : m_keys.size() + 1;
}

int SchedulerProjectsBaseModel::rowOf(const QString& key) const {
	// the keys are in the order of the map
	auto found = std::lower_bound(m_keys.begin(), m_keys.end(), SchedulerAccounting::key(key));
	return found != m_keys.end() && *found == SchedulerAccounting::key(key) ? int(found - m_keys.begin()) : -1;
}

bool SchedulerProjectsBaseModel::matches(int row, const QString& filter) const {
	const SchedulerProject *shown = project(row);
	return shown && (shown->id.contains(filter, Qt::CaseInsensitive) || shown->title.contains(filter, Qt::CaseInsensitive));
}

QString SchedulerProjectsBaseModel::totalTitle() const {
	if (filter().isEmpty()) return "Total";
	int shown = 0;
	forShown([&shown](const SchedulerProject&) { shown++; });
	return QString("Total of %1 of %2").arg(shown).arg(m_keys.size());
}

/* the projects that were added and deleted, the other rows stay: so do the selection and a cell being edited */
void SchedulerProjectsBaseModel::updateRows() {
	const QStringList keys = m_accounting->projects().keys();
	if (keys.isEmpty() || m_keys.isEmpty()) {
		// the total comes with the first project and goes with the last one
		if (keys == m_keys) return;
		beginResetModel();
		m_keys = keys;
		sumUp();
		endResetModel();
		return;
	}
	for (int row = m_keys.size() - 1; row >= 0; row--) {
		if (std::binary_search(keys.begin(), keys.end(), m_keys[row])) continue;
		beginRemoveRows(QModelIndex(), row, row);
		m_keys.removeAt(row);
		endRemoveRows();
	}
	for (int row = 0; row < keys.size(); row++) {
		if (row < m_keys.size() && m_keys[row] == keys[row]) continue;
		beginInsertRows(QModelIndex(), row, row);
		m_keys.insert(row, keys[row]);
		endInsertRows();
	}
}

void SchedulerProjectsBaseModel::rowChanged(int row) {
	if (row >= 0) emit dataChanged(index(row, 0), index(row, columnCount() - 1));
}

void SchedulerProjectsBaseModel::onChanged(const SchedulerAccountingChange& change) {
	if (change.what & SchedulerAccountingChange::Semesters) {
		// other columns
		beginResetModel();
		m_keys = m_accounting->projects().keys();
		columnsChanged();
		sumUp();
		endResetModel();
		return;
	}
	if (change.what & SchedulerAccountingChange::List) {
		// an added project may be before the end of a list that has none of them left
		if (std::none_of(m_keys.begin(), m_keys.end(), [this](const QString& key) { return m_accounting->projects().contains(key); })) {
			beginResetModel();
			m_keys = m_accounting->projects().keys();
			sumUp();
			endResetModel();
			return;
		}
		updateRows();
	}
	if (change.what & SchedulerAccountingChange::List || !change.projects.isEmpty()) {
		sumUp();
		for (const QString& key : change.projects) rowChanged(rowOf(key));
		rowChanged(totalRow());
	}
}

void SchedulerProjectsBaseModel::filterChanged() {
	sumUp();
	rowChanged(totalRow());
}

// MARK: The cells

QVariant SchedulerProjectsBaseModel::data(const QModelIndex& index, int role) const {
	if (!index.isValid() || index.row() >= rowCount()) return QVariant();
	const int column = index.column();
	if (role == Qt::TextAlignmentRole) return int(alignment(column) | Qt::AlignVCenter);
	if (role == LookRole) return headerData(column, Qt::Horizontal, LookRole);
	const bool is_total = index.row() == totalRow();
	if (role == Qt::FontRole) {
		if (!is_total && !isBold(column)) return QVariant();
		QFont font;
		font.setBold(true);
		return font;
	}
	if (is_total) return total(column, role);
	const SchedulerProject *shown = project(index.row());
	if (!shown) return QVariant();
	const QString semester = semesterOf(column);
	if (!semester.isEmpty()) {
		if (role == FieldRole) return true;
		auto edit = m_edits.isEmpty() ? m_edits.constEnd() : m_edits.constFind(editKey(m_keys[index.row()], semester));
		const bool edited = edit != m_edits.constEnd();
		if (role == EditStateRole) return edited ? edit->state : int(Settled);
		if (edited && role == Qt::DisplayRole) return edit->text.isEmpty() ? NONE : edit->text;
		if (edited && role == Qt::EditRole) return edit->text;
		if (edited && role == Qt::ToolTipRole && edit->state == Refused) return edit->message;
		if (role == Qt::EditRole) {
			auto hours = shown->hours.constFind(semester);
			return hours == shown->hours.constEnd() ? QString() : SchedulerHours::text(hours.value());
		}
	}
	return value(*shown, column, role);
}

Qt::ItemFlags SchedulerProjectsBaseModel::flags(const QModelIndex& index) const {
	if (!index.isValid()) return Qt::NoItemFlags;
	if (index.row() == totalRow()) return Qt::ItemIsEnabled;
	Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
	const SchedulerProject *shown = project(index.row());
	// a project known only from the table of the agent has no hours to edit yet
	if (shown && !shown->property.isEmpty() && !semesterOf(index.column()).isEmpty()) flags |= Qt::ItemIsEditable;
	return flags;
}

bool SchedulerProjectsBaseModel::setData(const QModelIndex& index, const QVariant& value, int role) {
	if (role != Qt::EditRole || !(flags(index) & Qt::ItemIsEditable)) return false;
	const SchedulerProject *edited = project(index.row());
	const QString semester = semesterOf(index.column()), key = editKey(m_keys[index.row()], semester);
	const QString text = value.toString().trimmed();
	m_edits.remove(key);
	qint64 seconds = 0;
	auto hours = edited->hours.constFind(semester);
	const bool allocated = hours != edited->hours.constEnd();
	if (!text.isEmpty() && !SchedulerHours::parse(text, &seconds)) {
		QString message = QString("'%1' is not a time: write hours like 12.5 or 12h30, up to %2, or nothing for no hours").arg(text).arg(int(SchedulerHours::MAX_HOURS));
		m_edits[key] = { Refused, text, message, QString() };
		emit dataChanged(index, index);
		emit refused(index, message);
		return true;
	}
	if (text.isEmpty() ? allocated : !allocated || hours.value() != seconds) {
		m_edits[key] = { Sent, text.isEmpty() ? QString() : SchedulerHours::text(seconds), QString(), edited->property };
		m_accounting->setHours(edited->id, semester, seconds, text.isEmpty());
	}
	emit dataChanged(index, index);
	return true;
}

void SchedulerProjectsBaseModel::onAnswered(const QString& property, bool ok, const QString& message) {
	if (m_edits.isEmpty()) return;
	QList<QPair<QString, QString>> cells;
	for (auto it = m_edits.begin(); it != m_edits.end();) {
		const QString key = it.key();
		// a refusal can come first without its message
		if (it->property != property || (it->state == Refused && ok)) {
			++it;
			continue;
		}
		cells.append(qMakePair(key.section(' ', 0, 0), key.section(' ', 1)));
		if (ok) {
			it = m_edits.erase(it);
		} else {
			it->state = Refused;
			it->message = message.isEmpty() ? QString("The scheduler refused these hours") : message;
			++it;
		}
	}
	for (const auto& cell : cells) {
		int row = rowOf(cell.first);
		for (int column = 0; row >= 0 && column < columnCount(); column++) {
			if (semesterOf(column) != cell.second) continue;
			QModelIndex changed = index(row, column);
			emit dataChanged(changed, changed);
			if (!ok && !message.isEmpty()) emit refused(changed, message);
		}
	}
}

// MARK: The accounts in the current semester

SchedulerAccountsModel::SchedulerAccountsModel(SchedulerAccounting *accounting, QObject *parent) : SchedulerProjectsBaseModel(accounting, parent) {
	SchedulerAccountsModel::sumUp();
}

QVariant SchedulerAccountsModel::headerData(int section, Qt::Orientation orientation, int role) const {
	static const char *titles[ColumnCount] = { "Project", "Title", "Hours", "Used", "Planned", "Left", "Tasks", "Use" };
	static const char *tips[ColumnCount] = {
		"The ID of the project, the @project of its tasks",
		"The title of the project",
		"The hours the project has in the current semester; edit them in the cell, like 12.5 or 12h30, empty for none",
		"The time of the runs that succeeded in this semester, with the adjustments",
		"The time of the runs of the project in the night plan",
		"What is left of the hours; a task of the project starts while it is above zero",
		"The tasks of the project",
		"Green is used, yellow is planned, grey is left; red when the hours are used up"
	};
	if (orientation != Qt::Horizontal || section < 0 || section >= ColumnCount) return QVariant();
	switch (role) {
		case Qt::DisplayRole: return QString(titles[section]);
		case Qt::ToolTipRole: return QString(tips[section]);
		case Qt::TextAlignmentRole: return int(alignment(section));
		default: return QVariant();
	}
}

QString SchedulerAccountsModel::semesterOf(int column) const {
	const SchedulerSemester *current = column == Hours ? accounting()->currentSemester() : nullptr;
	return current ? current->name : QString();
}

Qt::Alignment SchedulerAccountsModel::alignment(int column) const {
	return column == Id || column == Title || column == Use ? Qt::AlignLeft : Qt::AlignRight;
}

QVariant SchedulerAccountsModel::value(const SchedulerProject& project, int column, int role) const {
	if (role == UsageRole) {
		if (column != Use) return QVariant();
		SchedulerUsage usage;
		usage.allocated = project.allocated;
		usage.total = project.total;
		usage.used = project.used;
		usage.planned = project.planned;
		return QVariant::fromValue(usage);
	}
	if (role == Qt::ToolTipRole) {
		if (!project.allocated) return QString("%1 has no hours in the current semester, its tasks do not start").arg(project.id);
		if (column == Title) return project.title;
		return QString("%1: used %2 of %3, %4 planned, %5 left").arg(project.id, SchedulerHours::text(project.used), SchedulerHours::text(project.total),
			SchedulerHours::text(project.planned), SchedulerHours::text(project.left));
	}
	if (role == SortRole) {
		// the projects without hours are before those with the least
		const double none = -1e12;
		switch (column) {
			case Id: return project.id;
			case Title: return project.title;
			case Hours: return project.allocated ? double(project.total) : none;
			case Used: return project.allocated ? double(project.used) : none;
			case Planned: return project.allocated ? double(project.planned) : none;
			case Left: return project.allocated ? double(project.left) : none;
			case Tasks: return project.tasks;
			// projects with their hours used up go by how much more they used
			default: return !project.allocated ? none : project.total > 0 ? double(project.used) / project.total : project.used > 0 ? 1e9 : 1;
		}
	}
	if (role != Qt::DisplayRole) return QVariant();
	switch (column) {
		case Id: return project.id;
		case Title: return project.title;
		case Tasks: return project.tasks;
		case Use: return project.allocated ? QString() : QString("no hours");
		default: break;
	}
	if (!project.allocated) return NONE;
	return SchedulerHours::text(column == Hours ? project.total : column == Used ? project.used : column == Planned ? project.planned : project.left);
}

QVariant SchedulerAccountsModel::total(int column, int role) const {
	if (role == Qt::DisplayRole && column == Id) return totalTitle();
	if (role == Qt::ToolTipRole) return QVariant();
	return value(m_total, column, role);
}

void SchedulerAccountsModel::sumUp() {
	m_total = SchedulerProject();
	forShown([this](const SchedulerProject& project) {
		m_total.allocated |= project.allocated;
		m_total.total += project.total;
		m_total.used += project.used;
		m_total.planned += project.planned;
		m_total.left += project.left;
		m_total.tasks += project.tasks;
	});
}

// MARK: The hours in every semester

SchedulerHoursModel::SchedulerHoursModel(SchedulerAccounting *accounting, QObject *parent) : SchedulerProjectsBaseModel(accounting, parent) {
	SchedulerHoursModel::columnsChanged();
	SchedulerHoursModel::sumUp();
}

void SchedulerHoursModel::columnsChanged() {
	const qint64 now = QDateTime::currentSecsSinceEpoch();
	const SchedulerSemester *current = accounting()->currentSemester();
	m_columns.clear();
	for (const SchedulerSemester& semester : accounting()->semesters()) {
		SemesterColumn column = { semester.name, QString(), Plain, 0 };
		if (current == &semester) {
			column.look = Marked;
			column.detail = semester.end ? "now, to " + scheduler_day_text(semester.end, now) : QString("now, open");
		} else if (semester.phase(now) == SchedulerSemester::Past) {
			column.look = Faded;
			column.detail = "ended " + scheduler_day_text(semester.end, now);
		} else {
			column.detail = "from " + scheduler_day_text(semester.start, now);
		}
		m_columns.append(column);
	}
}

int SchedulerHoursModel::currentColumn() const {
	for (int i = 0; i < m_columns.size(); i++) {
		if (m_columns[i].look == Marked) return FirstSemester + i;
	}
	return -1;
}

QVariant SchedulerHoursModel::headerData(int section, Qt::Orientation orientation, int role) const {
	if (orientation != Qt::Horizontal || section < 0 || section >= columnCount()) return QVariant();
	if (role == Qt::TextAlignmentRole) return int(alignment(section));
	if (section < FirstSemester) {
		if (role == Qt::DisplayRole) return QString(section == Id ? "Project" : "Title");
		return QVariant();
	}
	const SemesterColumn& column = m_columns[section - FirstSemester];
	switch (role) {
		case Qt::DisplayRole: return column.name + "\n" + column.detail;
		case LookRole: return column.look;
		case Qt::ToolTipRole: return QString("The hours of the projects in the semester %1, %2; edit them in the cells").arg(column.name, column.detail);
		default: return QVariant();
	}
}

QString SchedulerHoursModel::semesterOf(int column) const {
	return column < FirstSemester || column >= columnCount() ? QString() : m_columns[column - FirstSemester].name;
}

Qt::Alignment SchedulerHoursModel::alignment(int column) const {
	return column < FirstSemester ? Qt::AlignLeft : Qt::AlignRight;
}

QVariant SchedulerHoursModel::value(const SchedulerProject& project, int column, int role) const {
	if (column < FirstSemester) {
		if (role == Qt::ToolTipRole && column == Title) return project.title;
		return role == Qt::DisplayRole || role == SortRole ? QVariant(column == Id ? project.id : project.title) : QVariant();
	}
	if (role != Qt::DisplayRole && role != SortRole && role != Qt::ToolTipRole) return QVariant();
	auto hours = project.hours.constFind(m_columns[column - FirstSemester].name);
	const bool allocated = hours != project.hours.constEnd();
	if (role == SortRole) return allocated ? double(hours.value()) : -1.0;
	if (role == Qt::DisplayRole) return allocated ? SchedulerHours::text(hours.value()) : NONE;
	return QString("The hours of %1 in the semester %2, like 12.5 or 12h30;\nempty: no hours, its tasks do not start then").arg(project.id, m_columns[column - FirstSemester].name);
}

QVariant SchedulerHoursModel::total(int column, int role) const {
	if (role != Qt::DisplayRole) return QVariant();
	if (column < FirstSemester) return column == Id ? totalTitle() : QString();
	return SchedulerHours::text(m_columns[column - FirstSemester].total);
}

void SchedulerHoursModel::sumUp() {
	for (SemesterColumn& column : m_columns) column.total = 0;
	forShown([this](const SchedulerProject& project) {
		// the projects have hours in few of the semesters
		for (SemesterColumn& column : m_columns) column.total += project.hours.value(column.name);
	});
}
