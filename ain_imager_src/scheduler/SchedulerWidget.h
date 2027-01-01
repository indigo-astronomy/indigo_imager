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

#ifndef __SCHEDULERWIDGET_H
#define __SCHEDULERWIDGET_H

#include <QWidget>
#include <QMap>
#include "exposureprogress.h"
#include "SchedulerProperty.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class QProgressBar;
class QTabWidget;
class QStackedWidget;
class QFrame;
class QTreeWidget;
class QTreeWidgetItem;
class QCheckBox;
class QDoubleSpinBox;
class QGridLayout;
class SchedulerTaskEditor;
class SchedulerAltitudeChart;
class SchedulerAccounting;
class SchedulerProjectsPage;
struct SchedulerAccountingChange;

/* The user interface of the INDIGO Scheduler Agent: a control panel with the
   state of the scheduler, and a view with the task list, the night plan, the
   run history, the settings and the task editor.

   The host passes the properties of the "Scheduler Agent" devices and of the
   Scripting Agent on the same server, and sends the requests of sendRequests(). */
class SchedulerWidget : public QWidget {
	Q_OBJECT
public:
	explicit SchedulerWidget(QWidget *parent = nullptr);

	QWidget *controlPanel() const { return m_control_panel; }

	/* true for the devices whose properties the widget needs */
	static bool isSchedulerDevice(const QString& device);
	bool wantsDevice(const QString& device) const;
	/* the properties the widget needs: of the scheduler and Scripting Agent, and the exposure ones of the Imager Agent */
	bool wantsProperty(const QString& device, const QString& name) const;

	void defineProperty(const SchedulerProperty& property);
	void updateProperty(const SchedulerProperty& property);
	/* the message that came with a property of a scheduler agent, before the property itself */
	void noteMessage(const QString& device, const QString& property, const QString& message);
	/* an empty name deletes all properties of the device */
	void deleteProperty(const QString& device, const QString& name);

	QString selectedAgent() const;
	/* "Scripting Agent" on the server of the selected scheduler */
	QString scriptingAgent() const;
	/* "Imager Agent" on the server of the selected scheduler */
	QString imagerAgent() const;
	/* "Mount Agent" on the server of the selected scheduler, it has the site */
	QString mountAgent() const;
	bool isRunning() const;
	/* the name of the task or hook the scheduler runs now, empty when none */
	bool isPaused() const;
	QString runningTask() const;
	/* the task list in the order the agent gives, by task ID, by state: running, planned by start, unplanned,
	   held back, hooks and finished last, by priority: urgent, high, normal, low and hooks, by level in each, or by
	   target type: coordinates, orbital elements and none, by state in each, or by project while the project time
	   accounting is on; the numbers are saved in the configuration of Ain, an unknown one is the order by state */
	enum TasksOrder { ORDER_BY_ID = 0, ORDER_BY_STATE = 1, ORDER_BY_TARGET = 2, ORDER_BY_PRIORITY = 3, ORDER_BY_PROJECT = 4 };
	void setTasksOrder(int order);
	int tasksOrder() const { return m_tasks_order_by; }
	/* the project time accounting of the selected agent */
	SchedulerAccounting *accounting() const { return m_accounting; }

signals:
	void sendRequests(const QList<SchedulerRequest>& requests);
	/* the host enumerates the properties of the newly selected agent */
	void agentSelected(const QString& agent);
	/* a message of the scheduler UI for the log of Ain */
	void logMessage(const QString& message, bool alert);
	/* the user changed the order of the task list */
	void tasksOrderChanged(int order);

private slots:
	void onAgentSelected(int index);
	void onTaskActivated(QTreeWidgetItem *item, int column);
	void onTasksContextMenu(const QPoint& pos);
	/* names a stored task in an item of AGENT_SCHEDULER_HOOKS, or clears the item when it names it already;
	   a task that is not hook-only is offered @priority hook first */
	void useAsHook(const QString& id, const QString& name, const QString& property, const QString& item, bool clear);
	void onExportTasks();
	void onImportTasks();

private:
	void buildControlPanel();
	QWidget *buildTasksPage();
	QWidget *buildPlanPage();
	QWidget *buildHistoryPage();
	QWidget *buildHooksPage();
	QWidget *buildSettingsPage();
	void addSetting(QGridLayout *grid, int *row, const char *name);

	void handleProperty(const SchedulerProperty& property);
	void handleScripting(const SchedulerProperty& property);
	void handleImager(const SchedulerProperty& property);
	void handleMount(const SchedulerProperty& property);
	void updateChart();
	/* the task list, the chart and the hook choices are shown again once after a burst of properties,
	   an add, a delete or a connection to an agent with many tasks, not once per property */
	enum Refresh { REFRESH_TASKS = 1, REFRESH_CHART = 2, REFRESH_HOOKS = 4 };
	static const int REFRESH_DELAY_MS = 150;
	void scheduleRefresh(int what);
	void refresh();
	void selectionChanged(QTreeWidget *from);
	void updateTaskProgress();
	void updateExposureProgress();
	void resetProgress();
	void clearAgent();

	void updateState();
	void updateTasks();
	void updateHookChoices();
	void discardEditorChanges();
	void updatePlan();
	void updateHistory();
	void filterHistory();
	void clearHistory();
	void filterTasks();
	void showTasksOrder();
	void onAccountingChanged(const SchedulerAccountingChange& change);
	void showProjectsTab();
	void showCurrentSemester();
	bool isWholeProject(const QString& filter, QTreeWidget *list, int column) const;
	void showProject(const QString& project);
	void showProjectTasks(const QString& project);
	void showProjectHistory(const QString& project);
	void updateTaskTimes();
	void updateSettings();
	void sendHooks();
	void sendSettings();
	void sendDurations();
	void updateDurations();
	void updateEditorRunning();
	void checkPendingResult(const SchedulerProperty& property);

	QString taskProperty(const QString& taskName) const;
	QString taskText(const QString& taskName) const;
	QString taskPropertyById(const QString& id) const;
	QString taskId(const QString& taskName) const;
	QString hookDisplay(const QString& value) const;
	QString hookValue(const QString& text) const;
	QStringList storedTaskNames() const;
	/* the texts of the stored tasks by name */
	QMap<QString, QString> storedTaskTexts() const;
	/* the task ID of the selected task, "#12" */
	QString selectedTask() const;

	/* a task by its ID, "#12"; the name is the one of the row, urgent: a run of the history of a
	   one-off urgent task, which is not stored */
	void editTask(const QString& id, const QString& name, bool urgent = false);
	void duplicateTask(const QString& id);
	// the Tasks tab shows the list or, opened from a task, the editor in its place
	void showEditor();
	void showTaskList();
	void updateUnsavedBar();
	void resetTask(const QString& id);
	void deleteTask(const QString& id);
	void abortTask();
	bool canAbortTask() const;
	void saveTaskToFile(const QString& name);
	void send(const QList<SchedulerRequest>& requests);
	void sendTask(const QString& property, const QString& text);

	QWidget *m_control_panel;
	QComboBox *m_agent_select;
	QPushButton *m_start_button;
	QPushButton *m_pause_button;
	QPushButton *m_stop_button;
	QPushButton *m_abort_button;
	QPushButton *m_abort_task_button;
	QLabel *m_state_label;
	QLabel *m_semester_label;
	// the status above the progress: rows of two lines and the tiles of the results
	QLabel *m_now_label;
	QLabel *m_next_label;
	QLabel *m_tonight_label;
	QWidget *m_tiles;
	QList<QLabel *> m_tile_values;
	void updateStatus(bool connected);
	QLabel *m_task_status;
	QLabel *m_sequence_label;
	QProgressBar *m_exposure_progress;
	QProgressBar *m_batch_progress;
	QProgressBar *m_sequence_progress;
	SchedulerAltitudeChart *m_chart;

	SchedulerAccounting *m_accounting = nullptr;
	SchedulerProjectsPage *m_projects_page = nullptr;
	// the project whose rows of the history are shown, hidden while the accounting is off

	QTabWidget *m_tabs;
	QTreeWidget *m_tasks = nullptr;
	QTreeWidget *m_plan;
	QTreeWidget *m_history;
	QLineEdit *m_history_filter = nullptr;
	QLineEdit *m_tasks_filter = nullptr;
	SchedulerTaskEditor *m_editor;
	QStackedWidget *m_tasks_stack;
	QWidget *m_tasks_list;
	QPushButton *m_editor_back;
	// the tab the editor was opened from, the back button returns to it
	QWidget *m_editor_origin = nullptr;
	QFrame *m_unsaved_bar;
	QWidget *m_plan_page;
	QWidget *m_history_page;
	QLabel *m_unsaved_label;
	// the parts of the task list that need the agent; New works without it
	QList<QWidget*> m_tasks_agent_widgets;

	QComboBox *m_night;
	// AGENT_SCHEDULER_STRATEGY, hidden for an agent without it
	QComboBox *m_strategy;
	QLabel *m_strategy_label;
	QMap<QString, QComboBox*> m_hooks;
	QMap<QString, QLabel*> m_hook_labels;
	QComboBox *m_safety_missing;
	QLabel *m_safety_missing_label;
	QLabel *m_safety_title;
	QLabel *m_conditions_title;
	// the items of AGENT_SCHEDULER_SETTINGS at their place on the page, the items this
	// version does not know are added under "Other"
	QMap<QString, QDoubleSpinBox*> m_settings;
	QMap<QString, QLabel*> m_setting_labels;
	QGridLayout *m_other_layout;
	QLabel *m_other_title;
	QStringList m_other_settings;
	// the items of AGENT_SCHEDULER_OPERATION_DURATIONS as the agent has them
	QLabel *m_durations_title;
	QGridLayout *m_durations_layout;
	QMap<QString, QDoubleSpinBox*> m_durations;
	QMap<QString, QLabel*> m_duration_labels;
	QStringList m_duration_names;
	QMap<QString, QCheckBox*> m_data;
	QLineEdit *m_data_dir;

	// the properties of the selected scheduler agent by name
	QMap<QString, SchedulerProperty> m_properties;
	// the REFRESH_ flags waiting for refresh()
	int m_refresh = 0;
	// the rows of the text tables of the task list, the plan and the history, by property name
	QMap<QString, QList<QStringList>> m_rows;
	// the sequence state of the Scripting Agent on its server
	SchedulerProperty m_sequence_state;
	SchedulerProperty m_step_state;
	SchedulerProperty m_loop_state;
	// the exposure state of the Imager Agent on its server
	SchedulerProperty m_imager_process;
	SchedulerProperty m_imager_stats;
	SchedulerProperty m_imager_batch;
	// the site of the Mount Agent on its server
	SchedulerProperty m_site;
	// the progress shows the last task the scheduler ran, from the start of its sequence to its end
	QString m_progress_current;
	QComboBox *m_tasks_order = nullptr;
	int m_tasks_order_by = ORDER_BY_STATE;
	bool m_progress_shown = false;
	// AGENT_ABORT_PROCESS is Busy for ABORT and ABORT_TASK alike, the item on in its first Busy update says which
	// (a graceful stop keeps GRACEFUL_STOP on)
	bool m_aborting_task = false;
	bool m_task_started = false;
	bool m_task_finished = false;
	// the last percentage of AGENT_SCHEDULER_TASK_PROGRESS while the task ran
	int m_task_percent = 0;
	bool m_exposure_running = false;
	ExposureProgress m_exposure_elapsed;
	// a selection made in one list while the other list follows it
	bool m_syncing_selection = false;

	// the property of the last task upload or edit sent from the editor, until its result arrives
	QString m_pending_property;
	// the last message of each property of the selected agent
	QMap<QString, QString> m_messages;
	// a result shown without a message; its message may come after the property
	QString m_result_property;
	bool m_result_ok = false;
};

#endif // __SCHEDULERWIDGET_H
