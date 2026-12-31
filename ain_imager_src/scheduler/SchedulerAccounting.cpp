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

#include "SchedulerAccounting.h"
#include "SchedulerHours.h"
#include "SchedulerTask.h"

#include <QRegularExpression>
#include <algorithm>

#define P_ACCOUNTING       AGENT_SCHEDULER_ACCOUNTING_PROPERTY_NAME
#define P_CURRENT_SEMESTER AGENT_SCHEDULER_CURRENT_SEMESTER_PROPERTY_NAME
#define P_ADD_SEMESTER     AGENT_SCHEDULER_ADD_SEMESTER_PROPERTY_NAME
#define P_DELETE_SEMESTER  AGENT_SCHEDULER_DELETE_SEMESTER_PROPERTY_NAME
#define P_ADD_PROJECT      AGENT_SCHEDULER_ADD_PROJECT_PROPERTY_NAME
#define P_DELETE_PROJECT   AGENT_SCHEDULER_DELETE_PROJECT_PROPERTY_NAME
#define P_ADJUST           AGENT_SCHEDULER_ADJUST_PROPERTY_NAME
#define P_PROJECTS         AGENT_SCHEDULER_PROJECTS_PROPERTY_NAME

/* "AGENT_SCHEDULER_SEMESTER_" of "AGENT_SCHEDULER_SEMESTER_%s" */
static const QString& semester_prefix() {
	static const QString prefix = QString(AGENT_SCHEDULER_SEMESTER_PROPERTY_NAME).section('%', 0, 0);
	return prefix;
}

static const QString& project_prefix() {
	static const QString prefix = QString(AGENT_SCHEDULER_PROJECT_PROPERTY_NAME).section('%', 0, 0);
	return prefix;
}

static qint64 parse_iso(const QString& text) {
	QDateTime time = QDateTime::fromString(text.trimmed(), Qt::ISODate);
	return time.isValid() ? time.toSecsSinceEpoch() : 0;
}

SchedulerAccounting::SchedulerAccounting(QObject *parent) : QObject(parent) {
	m_gather.setSingleShot(true);
	connect(&m_gather, &QTimer::timeout, this, &SchedulerAccounting::flush);
}

bool SchedulerAccounting::handles(const QString& property) {
	static const QSet<QString> names = { P_ACCOUNTING, P_CURRENT_SEMESTER, P_ADD_SEMESTER, P_DELETE_SEMESTER, P_ADD_PROJECT, P_DELETE_PROJECT, P_ADJUST, P_PROJECTS };
	return names.contains(property) || property.startsWith(project_prefix()) || property.startsWith(semester_prefix());
}

QString SchedulerAccounting::isoTime(qint64 time) {
	return time == 0 ? QString() : QDateTime::fromSecsSinceEpoch(time, Qt::UTC).toString("yyyy-MM-ddTHH:mm:ssZ");
}

// MARK: The properties of the agent

void SchedulerAccounting::setAgent(const QString& agent) {
	if (agent == m_agent) return;
	clear();
	m_agent = agent;
}

void SchedulerAccounting::clear() {
	m_available = m_enabled = false;
	m_semesters.clear();
	m_projects.clear();
	m_project_properties.clear();
	m_exhausted_tasks.clear();
	m_deleted.clear();
	m_current.clear();
	m_next.clear();
	m_left.clear();
	m_asked.clear();
	m_messages.clear();
	m_answered.clear();
	m_change.projects.clear();
	m_change.what = SchedulerAccountingChange::Mode | SchedulerAccountingChange::Semesters | SchedulerAccountingChange::Current | SchedulerAccountingChange::List;
	flush();
}

/* The views follow after the burst: a change of the semesters deletes and defines every project again. The
   wait starts again with every property, up to a limit, so that the views do not see half of the burst. */
void SchedulerAccounting::touch(int what, const QString& project) {
	if (!m_gather.isActive()) m_gathering.start();
	m_change.what |= what;
	if (!project.isEmpty()) m_change.projects.insert(project);
	m_gather.start(int(qBound<qint64>(0, GATHER_MAX_MS - m_gathering.elapsed(), GATHER_MS)));
}

void SchedulerAccounting::flush() {
	m_gather.stop();
	for (const QString& key : qAsConst(m_deleted)) {
		auto project = m_projects.find(key);
		if (project == m_projects.end()) continue;
		m_projects.erase(project);
		m_change.what |= SchedulerAccountingChange::List;
	}
	m_deleted.clear();
	if (m_change.isEmpty()) return;
	SchedulerAccountingChange change;
	std::swap(change, m_change);
	emit changed(change);
}

void SchedulerAccounting::noteMessage(const QString& property, const QString& message) {
	auto late = m_answered.find(property);
	if (late != m_answered.end()) {
		bool ok = late.value();
		m_answered.erase(late);
		emit answered(property, ok, message);
	} else if (m_asked.contains(property)) {
		m_messages[property] = message;
	}
}

void SchedulerAccounting::update(const SchedulerProperty& property) {
	const QString& name = property.name;
	if (name == P_ACCOUNTING) {
		bool enabled = property.on(AGENT_SCHEDULER_ACCOUNTING_ENABLED_ITEM_NAME);
		if (!m_available || enabled != m_enabled) {
			m_available = true;
			m_enabled = enabled;
			touch(SchedulerAccountingChange::Mode);
		}
	} else if (name == P_CURRENT_SEMESTER) {
		QString current = property.text(AGENT_SCHEDULER_CURRENT_SEMESTER_NAME_ITEM_NAME);
		QString next = property.text(AGENT_SCHEDULER_CURRENT_SEMESTER_NEXT_ITEM_NAME);
		QString left = property.text(AGENT_SCHEDULER_CURRENT_SEMESTER_LEFT_ITEM_NAME);
		// another current semester has other columns, only the time left is shown in one place
		if (current != m_current) touch(SchedulerAccountingChange::Semesters);
		if (current != m_current || next != m_next || left != m_left) touch(SchedulerAccountingChange::Current);
		m_current = current;
		m_next = next;
		m_left = left;
	} else if (name == P_PROJECTS) {
		updateTable(property);
	} else if (name.startsWith(semester_prefix())) {
		updateSemester(property);
	} else if (name.startsWith(project_prefix())) {
		updateProject(property);
	}

	auto asked = m_asked.find(name);
	if (asked != m_asked.end() && (property.state == SCHEDULER_OK || property.state == SCHEDULER_ALERT)) {
		if (--asked.value() <= 0) m_asked.erase(asked);
		bool ok = property.state == SCHEDULER_OK;
		QString message = m_messages.take(name);
		// the message may still come
		if (message.isEmpty()) m_answered[name] = ok;
		// the views have the new values when they get the answer
		if (ok) flush();
		emit answered(name, ok, message);
	}
}

void SchedulerAccounting::updateSemester(const SchedulerProperty& property) {
	SchedulerSemester semester;
	semester.property = property.name;
	// the name of the property has '_' for each '.', the label has the name itself: "Semester 2026.2"
	semester.name = property.label.section(' ', 1);
	if (semester.name.isEmpty()) semester.name = property.name.mid(semester_prefix().size());
	semester.start = parse_iso(property.text(AGENT_SCHEDULER_SEMESTER_START_ITEM_NAME));
	semester.end = parse_iso(property.text(AGENT_SCHEDULER_SEMESTER_END_ITEM_NAME));
	auto known = std::find_if(m_semesters.begin(), m_semesters.end(), [&](const SchedulerSemester& s) { return s.property == property.name; });
	if (known != m_semesters.end()) {
		if (known->start == semester.start && known->end == semester.end && known->name == semester.name) return;
		m_semesters.erase(known);
	}
	auto place = std::upper_bound(m_semesters.begin(), m_semesters.end(), semester, [](const SchedulerSemester& a, const SchedulerSemester& b) { return a.start < b.start; });
	m_semesters.insert(place, semester);
	touch(SchedulerAccountingChange::Semesters);
}

void SchedulerAccounting::updateProject(const SchedulerProperty& property) {
	// "2026B-017 Nearby galaxies", an ID has no spaces; the name of the property has '_' for each '.'
	QString id = property.label.section(' ', 0, 0);
	if (id.isEmpty()) id = property.name.mid(project_prefix().size());
	QString key = SchedulerAccounting::key(id);
	m_deleted.remove(key);
	bool added = !m_projects.contains(key);
	SchedulerProject& project = m_projects[key];
	QString title = project.title;
	QHash<QString, qint64> hours;
	for (const SchedulerItem& item : property.items) {
		if (item.name == AGENT_SCHEDULER_PROJECT_TITLE_ITEM_NAME) {
			title = item.text;
			continue;
		}
		qint64 seconds;
		if (SchedulerHours::parse(item.text, &seconds)) hours[item.name] = seconds;
	}
	bool changed = added || project.id != id || project.title != title || project.hours != hours;
	project.id = id;
	project.title = title;
	project.property = property.name;
	project.hours = hours;
	m_project_properties[property.name] = key;
	if (changed) touch(added ? SchedulerAccountingChange::List : 0, key);
}

/* AGENT_SCHEDULER_PROJECTS, the accounts of the projects in the current semester; a project the table has first
   gets its hours with its own property */
void SchedulerAccounting::updateTable(const SchedulerProperty& property) {
	QStringList names;
	for (const QString& name : property.text(AGENT_SCHEDULER_PROJECTS_HEADER_ITEM_NAME).split('|')) names.append(name.trimmed());
	const int c_id = names.indexOf("PROJECT"), c_title = names.indexOf("TITLE"), c_hours = names.indexOf("HOURS"), c_used = names.indexOf("USED"),
		c_planned = names.indexOf("PLANNED"), c_left = names.indexOf("REMAINING"), c_tasks = names.indexOf("TASKS");
	if (c_id < 0) return;
	QSet<QString> listed;
	for (const SchedulerItem& item : property.items) {
		if (item.name == AGENT_SCHEDULER_PROJECTS_HEADER_ITEM_NAME || item.text.isEmpty()) continue;
		QString key = SchedulerAccounting::key(item.text.section('|', c_id, c_id));
		listed.insert(key);
		auto known = m_projects.find(key);
		if (known != m_projects.end() && known->row == item.text) continue;
		bool added = known == m_projects.end();
		SchedulerProject& project = m_projects[key];
		const QStringList values = scheduler_label_columns(item.text, names.size());
		if (added) {
			project.id = values.value(c_id);
			project.title = values.value(c_title);
		}
		auto time = [&values](int column) {
			qint64 seconds = 0;
			return SchedulerHours::parse(values.value(column), &seconds, true) ? seconds : 0;
		};
		project.row = item.text;
		project.allocated = !values.value(c_hours).isEmpty();
		project.total = time(c_hours);
		project.used = time(c_used);
		project.planned = time(c_planned);
		project.left = time(c_left);
		project.tasks = values.value(c_tasks).toInt();
		touch(added ? SchedulerAccountingChange::List : 0, key);
	}
	// a project known only from the table goes with its row
	for (auto it = m_projects.begin(); it != m_projects.end(); ++it) {
		if (it->property.isEmpty() && !listed.contains(it.key())) {
			m_deleted.insert(it.key());
			touch(0);
		}
	}
}

void SchedulerAccounting::remove(const QString& property) {
	if (property == P_ACCOUNTING) {
		m_available = m_enabled = false;
		touch(SchedulerAccountingChange::Mode);
	} else if (property.startsWith(semester_prefix())) {
		for (int i = 0; i < m_semesters.size(); i++) {
			if (m_semesters[i].property != property) continue;
			m_semesters.remove(i);
			touch(SchedulerAccountingChange::Semesters);
			break;
		}
	} else if (property.startsWith(project_prefix())) {
		QString key = m_project_properties.take(property);
		if (key.isEmpty()) return;
		m_deleted.insert(key);
		touch(0);
	}
}

// MARK: The accounting

const SchedulerSemester *SchedulerAccounting::semester(const QString& name) const {
	for (const SchedulerSemester& semester : m_semesters) {
		if (!name.isEmpty() && semester.name.compare(name, Qt::CaseInsensitive) == 0) return &semester;
	}
	return nullptr;
}

const SchedulerProject *SchedulerAccounting::project(const QString& id) const {
	auto project = m_projects.constFind(key(id));
	return project == m_projects.constEnd() ? nullptr : &project.value();
}

int SchedulerAccounting::projectsIn(const QString& semester) const {
	int count = 0;
	for (const SchedulerProject& project : m_projects) {
		if (project.hours.contains(semester)) count++;
	}
	return count;
}

static bool valid_name(const QString& name, int size) {
	static const QRegularExpression characters("^[A-Za-z0-9.-]+$");
	return name.size() <= size && characters.match(name).hasMatch();
}

QString SchedulerAccounting::semesterNameError(const QString& name) {
	if (!valid_name(name, 32)) return "The name has 1 to 32 letters, digits, dots and dashes, like 2027A";
	if (!name.compare("TITLE", Qt::CaseInsensitive) || !name.compare("PROJECT", Qt::CaseInsensitive)) return QString("%1 can not be the name of a semester").arg(name);
	return QString();
}

QString SchedulerAccounting::projectIdError(const QString& id) {
	return valid_name(id, 56) ? QString() : QString("The ID has 1 to 56 letters, digits, dots and dashes, like 2026B-017");
}

QString SchedulerAccounting::titleError(const QString& title) {
	static const QRegularExpression refused("[|\\x00-\\x1f\\x7f]");
	if (title.contains(refused)) return "The title can not have the character |";
	return title.toUtf8().size() <= 127 ? QString() : QString("The title is too long");
}

// MARK: Requests

QString SchedulerAccounting::request(const QString& property, const QStringList& items, const QStringList& values) {
	m_asked[property]++;
	m_messages.remove(property);
	m_answered.remove(property);
	emit sendRequests({ SchedulerRequest::text(m_agent, property, items, values) });
	return property;
}

QString SchedulerAccounting::setEnabled(bool enabled) {
	m_asked[P_ACCOUNTING]++;
	m_answered.remove(P_ACCOUNTING);
	emit sendRequests({ SchedulerRequest::switches1(m_agent, P_ACCOUNTING, enabled ? AGENT_SCHEDULER_ACCOUNTING_ENABLED_ITEM_NAME : AGENT_SCHEDULER_ACCOUNTING_DISABLED_ITEM_NAME) });
	return P_ACCOUNTING;
}

QString SchedulerAccounting::addSemester(const QString& name, qint64 start, qint64 end, const QString& copyFrom) {
	return request(P_ADD_SEMESTER, { AGENT_SCHEDULER_ADD_SEMESTER_NAME_ITEM_NAME, AGENT_SCHEDULER_ADD_SEMESTER_START_ITEM_NAME,
		AGENT_SCHEDULER_ADD_SEMESTER_END_ITEM_NAME, AGENT_SCHEDULER_ADD_SEMESTER_COPY_FROM_ITEM_NAME }, { name, isoTime(start), isoTime(end), copyFrom });
}

QString SchedulerAccounting::editSemester(const QString& name, qint64 start, qint64 end) {
	const SchedulerSemester *edited = semester(name);
	if (!edited) return QString();
	return request(edited->property, { AGENT_SCHEDULER_SEMESTER_START_ITEM_NAME, AGENT_SCHEDULER_SEMESTER_END_ITEM_NAME }, { isoTime(start), isoTime(end) });
}

QString SchedulerAccounting::deleteSemester(const QString& name) {
	return request(P_DELETE_SEMESTER, { AGENT_SCHEDULER_DELETE_SEMESTER_NAME_ITEM_NAME }, { name });
}

QString SchedulerAccounting::addProject(const QString& id, const QString& title) {
	return request(P_ADD_PROJECT, { AGENT_SCHEDULER_ADD_PROJECT_PROJECT_ITEM_NAME, AGENT_SCHEDULER_ADD_PROJECT_TITLE_ITEM_NAME }, { id, title });
}

QString SchedulerAccounting::setTitle(const QString& id, const QString& title) {
	const SchedulerProject *edited = project(id);
	if (!edited || edited->property.isEmpty()) return QString();
	return request(edited->property, { AGENT_SCHEDULER_PROJECT_TITLE_ITEM_NAME }, { title });
}

QString SchedulerAccounting::setHours(const QString& id, const QString& semester, qint64 seconds, bool clear) {
	const SchedulerProject *edited = project(id);
	if (!edited || edited->property.isEmpty()) return QString();
	return request(edited->property, { semester }, { clear ? QString() : SchedulerHours::decimal(seconds) });
}

QString SchedulerAccounting::deleteProject(const QString& id) {
	return request(P_DELETE_PROJECT, { AGENT_SCHEDULER_DELETE_PROJECT_PROJECT_ITEM_NAME }, { id });
}

QString SchedulerAccounting::adjust(const QString& id, const QString& semester, qint64 seconds, const QString& note) {
	return request(P_ADJUST, { AGENT_SCHEDULER_ADJUST_PROJECT_ITEM_NAME, AGENT_SCHEDULER_ADJUST_SEMESTER_ITEM_NAME, AGENT_SCHEDULER_ADJUST_HOURS_ITEM_NAME,
		AGENT_SCHEDULER_ADJUST_NOTE_ITEM_NAME }, { id, semester, SchedulerHours::decimal(seconds), note });
}
