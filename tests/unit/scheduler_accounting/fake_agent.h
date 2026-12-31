// The accounting of the Scheduler Agent in memory: it answers the requests of the widgets with the properties and the
// messages the agent sends, see "Project time accounting" of SCHEDULER.md.
#ifndef FAKE_AGENT_H
#define FAKE_AGENT_H

#include <QMap>
#include <QObject>
#include <functional>
#include "SchedulerProperty.h"

class FakeAgent : public QObject {
	Q_OBJECT
public:
	struct Semester { QString name; qint64 start, end; };
	struct Project { QString id, title; QMap<QString, QString> hours; double used = 0, planned = 0; int tasks = 0; };

	QString device = "Scheduler Agent";
	bool enabled = false;
	QList<Semester> semesters;	// by start
	QMap<QString, Project> projects;
	QList<SchedulerRequest> requests;	// all it got
	bool silent = false;	// it does not answer
	bool message_first = true;	// false: the message comes after its property, as from INDIGO 3

	/* where the properties go */
	std::function<void(const SchedulerProperty&)> define;
	std::function<void(const QString& property)> remove;
	std::function<void(const QString& property, const QString& message)> message;

	/* the accounting of the mockup: 3 semesters around now, 6 projects */
	void fill();
	/* as large as the agent allows by default */
	void fillMany(int project_count, int semester_count);
	/* every property, as at the connection */
	void defineAll();

	void defineAccounting(int state = SCHEDULER_OK);
	void defineCurrent();
	void defineSemester(const Semester& semester, int state = SCHEDULER_OK);
	void defineProject(const Project& project, int state = SCHEDULER_OK);
	void defineTable();
	const Semester *current() const;

	static QString semesterProperty(QString name) { return "AGENT_SCHEDULER_SEMESTER_" + name.replace('.', '_'); }
	static QString projectProperty(QString id) { return "AGENT_SCHEDULER_PROJECT_" + id.replace('.', '_'); }
	static SchedulerProperty text(const QString& device, const QString& name, const QString& label, int state, const QList<QPair<QString, QString>>& items);

public slots:
	void onRequests(const QList<SchedulerRequest>& requests);

private:
	void handle(const SchedulerRequest& request);
	void answer(const QString& property, bool ok, const QString& text, std::function<void()> send = nullptr);
	void redefineProjects();
};

#endif
