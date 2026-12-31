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

#ifndef __SCHEDULERACCOUNTING_H
#define __SCHEDULERACCOUNTING_H

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVector>
#include <indigo/indigo_names.h>
#include "SchedulerProperty.h"

// not in the INDIGO SDK of Ain yet
#ifndef AGENT_SCHEDULER_ACCOUNTING_PROPERTY_NAME
#define AGENT_SCHEDULER_ACCOUNTING_PROPERTY_NAME "AGENT_SCHEDULER_ACCOUNTING"
#define AGENT_SCHEDULER_ACCOUNTING_ENABLED_ITEM_NAME "ENABLED"
#define AGENT_SCHEDULER_ACCOUNTING_DISABLED_ITEM_NAME "DISABLED"
#define AGENT_SCHEDULER_CURRENT_SEMESTER_PROPERTY_NAME "AGENT_SCHEDULER_CURRENT_SEMESTER"
#define AGENT_SCHEDULER_CURRENT_SEMESTER_NAME_ITEM_NAME "NAME"
#define AGENT_SCHEDULER_CURRENT_SEMESTER_START_ITEM_NAME "START"
#define AGENT_SCHEDULER_CURRENT_SEMESTER_END_ITEM_NAME "END"
#define AGENT_SCHEDULER_CURRENT_SEMESTER_LEFT_ITEM_NAME "LEFT"
#define AGENT_SCHEDULER_CURRENT_SEMESTER_NEXT_ITEM_NAME "NEXT"
#define AGENT_SCHEDULER_ADD_SEMESTER_PROPERTY_NAME "AGENT_SCHEDULER_ADD_SEMESTER"
#define AGENT_SCHEDULER_ADD_SEMESTER_NAME_ITEM_NAME "NAME"
#define AGENT_SCHEDULER_ADD_SEMESTER_START_ITEM_NAME "START"
#define AGENT_SCHEDULER_ADD_SEMESTER_END_ITEM_NAME "END"
#define AGENT_SCHEDULER_ADD_SEMESTER_COPY_FROM_ITEM_NAME "COPY_FROM"
#define AGENT_SCHEDULER_SEMESTER_PROPERTY_NAME "AGENT_SCHEDULER_SEMESTER_%s"
#define AGENT_SCHEDULER_SEMESTER_START_ITEM_NAME "START"
#define AGENT_SCHEDULER_SEMESTER_END_ITEM_NAME "END"
#define AGENT_SCHEDULER_DELETE_SEMESTER_PROPERTY_NAME "AGENT_SCHEDULER_DELETE_SEMESTER"
#define AGENT_SCHEDULER_DELETE_SEMESTER_NAME_ITEM_NAME "NAME"
#define AGENT_SCHEDULER_ADD_PROJECT_PROPERTY_NAME "AGENT_SCHEDULER_ADD_PROJECT"
#define AGENT_SCHEDULER_ADD_PROJECT_PROJECT_ITEM_NAME "PROJECT"
#define AGENT_SCHEDULER_ADD_PROJECT_TITLE_ITEM_NAME "TITLE"
#define AGENT_SCHEDULER_PROJECT_PROPERTY_NAME "AGENT_SCHEDULER_PROJECT_%s"
#define AGENT_SCHEDULER_PROJECT_TITLE_ITEM_NAME "TITLE"
#define AGENT_SCHEDULER_ADJUST_PROPERTY_NAME "AGENT_SCHEDULER_ADJUST"
#define AGENT_SCHEDULER_ADJUST_PROJECT_ITEM_NAME "PROJECT"
#define AGENT_SCHEDULER_ADJUST_SEMESTER_ITEM_NAME "SEMESTER"
#define AGENT_SCHEDULER_ADJUST_HOURS_ITEM_NAME "HOURS"
#define AGENT_SCHEDULER_ADJUST_NOTE_ITEM_NAME "NOTE"
#define AGENT_SCHEDULER_DELETE_PROJECT_PROPERTY_NAME "AGENT_SCHEDULER_DELETE_PROJECT"
#define AGENT_SCHEDULER_DELETE_PROJECT_PROJECT_ITEM_NAME "PROJECT"
#define AGENT_SCHEDULER_PROJECTS_PROPERTY_NAME "AGENT_SCHEDULER_PROJECTS"
#define AGENT_SCHEDULER_PROJECTS_HEADER_ITEM_NAME "HEADER"
#endif

/* A semester, both of its ends are in it. */
struct SchedulerSemester {
	QString name;
	QString property;
	qint64 start = 0;	// seconds since the epoch
	qint64 end = 0;	// 0 while it is open

	enum Phase { Past, Current, Future };
	Phase phase(qint64 now) const {
		return start > now ? Future : end != 0 && end < now ? Past : Current;
	}
};

/* A project, its hours by semester and its account in the current semester; times in seconds. */
struct SchedulerProject {
	QString id;
	QString title;
	QString property;	// empty for a project known only from the table of the agent
	QHash<QString, qint64> hours;	// by semester name, a semester without an allocation is not in it

	// the row of AGENT_SCHEDULER_PROJECTS, as it is, to parse only the rows that change
	QString row;
	bool allocated = false;	// it has hours in the current semester
	qint64 total = 0;
	qint64 used = 0;
	qint64 planned = 0;
	qint64 left = 0;
	int tasks = 0;
};

/* What a burst of properties changed. */
struct SchedulerAccountingChange {
	enum What {
		Mode = 1,	// the accounting was turned on or off, or the agent has it now
		Semesters = 2,	// a semester was added, deleted or has other ends
		Current = 4,	// the current semester or its time left
		List = 8	// a project was added or deleted
	};
	int what = 0;
	QSet<QString> projects;	// the keys of the projects with other values

	bool isEmpty() const { return what == 0 && projects.isEmpty(); }
};

/* The project time accounting of the selected Scheduler Agent: the semesters, the projects and their hours.
   It has no widgets. The host passes the properties of the agent, the views follow changed(), which gathers
   the properties of a burst, and change the accounting with the requests below; answered() has the answer of
   the agent to each. */
class SchedulerAccounting : public QObject {
	Q_OBJECT
public:
	explicit SchedulerAccounting(QObject *parent = nullptr);

	/* true for the properties of the accounting */
	static bool handles(const QString& property);

	void setAgent(const QString& agent);
	QString agent() const { return m_agent; }
	void update(const SchedulerProperty& property);
	void remove(const QString& property);
	/* the message of a property, which comes before the property or, from INDIGO 3, apart from it */
	void noteMessage(const QString& property, const QString& message);
	void clear();
	/* tells what changed right away, not after the burst */
	void flush();

	/* the agent has the accounting */
	bool isAvailable() const { return m_available; }
	bool isEnabled() const { return m_enabled; }

	/* the semesters by their start */
	const QVector<SchedulerSemester>& semesters() const { return m_semesters; }
	const SchedulerSemester *semester(const QString& name) const;
	/* the current and the next semester by the clock of the agent, nullptr for none */
	const SchedulerSemester *currentSemester() const { return semester(m_current); }
	const SchedulerSemester *nextSemester() const { return semester(m_next); }
	/* "31d 05h", "5h12", "open" or why there is none, as the agent gives it */
	QString timeLeft() const { return m_left; }

	/* the projects by key, the ID in small letters: the agent ignores the case */
	const QMap<QString, SchedulerProject>& projects() const { return m_projects; }
	const SchedulerProject *project(const QString& id) const;
	static QString key(const QString& id) { return id.trimmed().toLower(); }
	/* the projects with hours in a semester */
	int projectsIn(const QString& semester) const;

	/* the tasks of each project, by key, that the agent defers because its hours are used up */
	void setExhaustedTasks(const QHash<QString, int>& tasks) { m_exhausted_tasks = tasks; }
	int exhaustedTasks(const QString& project) const { return m_exhausted_tasks.value(key(project)); }

	/* why the agent would refuse a name, empty for a good one */
	static QString semesterNameError(const QString& name);
	static QString projectIdError(const QString& id);
	static QString titleError(const QString& title);

	/* The requests. Each returns the property that is answered. */
	QString setEnabled(bool enabled);
	QString addSemester(const QString& name, qint64 start, qint64 end, const QString& copyFrom);
	QString editSemester(const QString& name, qint64 start, qint64 end);
	QString deleteSemester(const QString& name);
	QString addProject(const QString& id, const QString& title);
	QString setTitle(const QString& id, const QString& title);
	/* clear: the project has no allocation in the semester */
	QString setHours(const QString& id, const QString& semester, qint64 seconds, bool clear = false);
	QString deleteProject(const QString& id);
	QString adjust(const QString& id, const QString& semester, qint64 seconds, const QString& note);

	/* "2026-08-01T00:00:00Z", empty for 0 */
	static QString isoTime(qint64 time);

signals:
	void changed(const SchedulerAccountingChange& change);
	/* the answer to a request, with the message of the agent; a message that comes after its property is told
	   in a second answer */
	void answered(const QString& property, bool ok, const QString& message);
	void sendRequests(const QList<SchedulerRequest>& requests);

private:
	void touch(int what, const QString& project = QString());
	void updateSemester(const SchedulerProperty& property);
	void updateProject(const SchedulerProperty& property);
	void updateTable(const SchedulerProperty& property);
	QString request(const QString& property, const QStringList& items, const QStringList& values);

	static const int GATHER_MS = 100;
	static const int GATHER_MAX_MS = 1000;

	QString m_agent;
	bool m_available = false;
	bool m_enabled = false;
	QVector<SchedulerSemester> m_semesters;
	QString m_current;
	QString m_next;
	QString m_left;
	QMap<QString, SchedulerProject> m_projects;
	QHash<QString, int> m_exhausted_tasks;
	// the key of a project by its property
	QHash<QString, QString> m_project_properties;
	// projects whose property was deleted: the agent defines it again right away when the semesters change
	QSet<QString> m_deleted;

	SchedulerAccountingChange m_change;
	QTimer m_gather;
	QElapsedTimer m_gathering;
	// the requests on their way, their messages, and an answer that came without one
	QHash<QString, int> m_asked;
	QHash<QString, QString> m_messages;
	QHash<QString, bool> m_answered;
};

#endif // __SCHEDULERACCOUNTING_H
