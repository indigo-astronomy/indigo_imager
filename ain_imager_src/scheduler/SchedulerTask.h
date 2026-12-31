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

#ifndef __SCHEDULERTASK_H
#define __SCHEDULERTASK_H

#include <QString>
#include <QStringList>
#include <QList>
#include <QPair>

/* A task of the INDIGO Scheduler Agent: a header of "// @key value" lines
   followed by a Sequencer.js body, see INDIGO_SCHEDULER_GUIDE.md.

   The header ends at the first line that does not start with "//", or that is
   a comment without "@", the same way the agent splits it. Empty "//" lines
   inside the header are dropped. Keys are kept in lower case, in their order. */
class SchedulerTask {
public:
	static SchedulerTask fromText(const QString& text);
	QString toText() const;

	QString value(const QString& key) const;
	bool has(const QString& key) const;
	void set(const QString& key, const QString& value);
	void remove(const QString& key);
	const QList<QPair<QString, QString>>& header() const { return m_header; }
	void setHeader(const QList<QPair<QString, QString>>& header) { m_header = header; }

	QString name() const { return value("task"); }

	const QString& body() const { return m_body; }
	void setBody(const QString& body) { m_body = body; }

	/* The header keys the agent knows, in the order the editor writes them. */
	static const QStringList& knownKeys();

private:
	QList<QPair<QString, QString>> m_header;
	QString m_body;
};

/* The columns of a row of the text tables of the agent, AGENT_SCHEDULER_TASKS, AGENT_SCHEDULER_PLAN
   and AGENT_SCHEDULER_HISTORY, as many as their HEADER has: columns joined by " | ", the last one
   may contain " | " itself. "-" stands for an empty column, missing columns are empty. */
QStringList scheduler_label_columns(const QString& label, int count = 6);

/* Whether a row of the run history passes the filter typed above it. Text is looked for in the task
   name, ignoring case: "jelly" finds "Jellyfish Nebula". A filter starting with "#" is the start of an
   ID, as it is typed: "#1" finds the runs of the tasks 1, 10 and 15, "#15." only those of the task 15,
   "#15.1" its runs 1 and 10, "#" alone every run. An event, like a stop, has no task ID and only its
   name. An empty filter passes every row. */
bool scheduler_history_matches(const QString& filter, const QString& id, const QString& name);

/* The same for a task of the task list: "#1" finds the tasks 1, 10 and 15, "#15." and the ID of a run,
   "#15.1", only the task 15. */
bool scheduler_task_matches(const QString& filter, const QString& id, const QString& name);

/* Whether the project of a task or a run passes the filter "@2026B-017" of its list, ignoring case: the whole project when
   exact, else its start, as it is typed. "@" alone passes those with a project. */
bool scheduler_project_matches(const QString& filter, bool exact, const QString& project);

/* The name of a copy of a task, as the INDIGO web UI names it: the name and " copy", the name cut
   so that it fits the 40 bytes of a task name. */
QString scheduler_copy_name(const QString& name);

/* The text of a copy of a task, the same task with the name of a copy. */
QString scheduler_copy_task(const QString& text);

#endif // __SCHEDULERTASK_H
