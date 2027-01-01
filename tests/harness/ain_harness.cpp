// Test helper, preloaded into ain_imager with LD_PRELOAD. It drives the real widgets from a
// command file, so the tests need no test hooks in the application.
//
//   AIN_CMD	commands to run, one per line, appended by the test
//   AIN_OUT	everything the commands report

#include <QtWidgets>
#include <malloc.h>

static QString cmd_path;
static QString out_path;
static qint64 cmd_pos = 0;
static QString next_file;
static QMessageBox::StandardButton next_answer = QMessageBox::No;

static void out(const QString &line) {
	QFile file(out_path);
	if (file.open(QIODevice::Append | QIODevice::Text)) {
		QTextStream(&file) << line << "\n";
	}
}

static QString bare(QString text) {
	return text.remove('&');
}

// File dialogs can not be answered headless, the code behind them still runs.
QString QFileDialog::getOpenFileName(QWidget *, const QString &, const QString &, const QString &, QString *, QFileDialog::Options) {
	return next_file;
}

QStringList QFileDialog::getOpenFileNames(QWidget *, const QString &, const QString &, const QString &, QString *, QFileDialog::Options) {
	return next_file.isEmpty() ? QStringList() : QStringList(next_file);
}

// Questions are answered with what the last "answer" command set, No if none, and reported.
QMessageBox::StandardButton QMessageBox::question(QWidget *, const QString &, const QString &text, QMessageBox::StandardButtons, QMessageBox::StandardButton) {
	out("QUESTION " + QString(text).replace('\n', ' '));
	return next_answer;
}

// Warnings are reported and closed at once.
QMessageBox::StandardButton QMessageBox::warning(QWidget *, const QString &, const QString &text, QMessageBox::StandardButtons, QMessageBox::StandardButton) {
	out("WARNING " + QString(text).replace('\n', ' '));
	return QMessageBox::Ok;
}

// Information boxes are reported and closed at once.
QMessageBox::StandardButton QMessageBox::information(QWidget *, const QString &, const QString &text, QMessageBox::StandardButtons, QMessageBox::StandardButton) {
	out("INFORMATION " + QString(text).replace('\n', ' '));
	return QMessageBox::Ok;
}

static QAction *find_action(const QString &text) {
	for (QWidget *widget : QApplication::allWidgets()) {
		for (QAction *action : widget->actions()) {
			if (bare(action->text()) == text) return action;
		}
	}
	return nullptr;
}

static QString combo_tag(QComboBox *combo) {
	for (int i = 0; i < combo->count(); i++) {
		QString item = combo->itemText(i);
		if (item.startsWith("Astrometry Agent") || item.startsWith("Platesolver Agent")) return "SOLVER_AGENT";
		if (item == "Current filter") return "FILTER";
		if (item.contains("Upload")) return "SOURCE";
	}
	return QString();
}

static QComboBox *find_combo(const QString &tag) {
	for (QWidget *widget : QApplication::allWidgets()) {
		QComboBox *combo = qobject_cast<QComboBox *>(widget);
		if (combo && combo_tag(combo) == tag) return combo;
	}
	return nullptr;
}

// a shown button first: the Capture and the Guide tabs both have a Preview button
static QPushButton *find_button(const QString &text) {
	QPushButton *hidden = nullptr;
	for (QWidget *widget : QApplication::allWidgets()) {
		QPushButton *button = qobject_cast<QPushButton *>(widget);
		if (!button || bare(button->text()) != text) continue;
		if (button->isVisible()) return button;
		if (!hidden) hidden = button;
	}
	return hidden;
}

// the log of ain_imager is a QTextEdit, the one of ain_platesolver a QPlainTextEdit; read-only text in a dialog,
// like Image Info of ain_platesolver, is not the log
static bool find_log(QString *text) {
	for (QWidget *widget : QApplication::allWidgets()) {
		QTextEdit *edit = qobject_cast<QTextEdit *>(widget);
		if (edit && edit->isReadOnly() && qobject_cast<QMainWindow *>(edit->window())) {
			*text = edit->toPlainText();
			return true;
		}
	}
	for (QWidget *widget : QApplication::allWidgets()) {
		QPlainTextEdit *edit = qobject_cast<QPlainTextEdit *>(widget);
		if (edit && edit->isReadOnly() && qobject_cast<QMainWindow *>(edit->window())) {
			*text = edit->toPlainText();
			return true;
		}
	}
	return false;
}

// the tool tabs of the main window, the one with the Capture tab
static QTabWidget *tool_tabs() {
	for (QWidget *widget : QApplication::allWidgets()) {
		QTabWidget *tabs = qobject_cast<QTabWidget *>(widget);
		if (tabs && tabs->count() > 0 && bare(tabs->tabText(0)) == "Capture") return tabs;
	}
	return nullptr;
}

static bool tab_hidden(QTabWidget *tabs, int index) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
	if (!tabs->isTabVisible(index)) return true;
#endif
	return !tabs->isTabEnabled(index);
}

static void dump() {
	out("DUMP");
	// TABS lists the tool tabs, a hidden one with its visible and enabled state, CURRENT the selected one and VIEWER whether the scheduler view is shown
	if (QTabWidget *tabs = tool_tabs()) {
		QStringList list;
		for (int i = 0; i < tabs->count(); i++) {
			QString state = "on";
			if (tab_hidden(tabs, i)) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
				state = QString("hidden(visible=%1,enabled=%2)").arg(tabs->isTabVisible(i) ? 1 : 0).arg(tabs->isTabEnabled(i) ? 1 : 0);
#else
				state = QString("hidden(enabled=%1)").arg(tabs->isTabEnabled(i) ? 1 : 0);
#endif
			}
			list << bare(tabs->tabText(i)) + ":" + state;
		}
		out("TABS " + list.join(" "));
		out("CURRENT " + bare(tabs->tabText(tabs->currentIndex())));
	}
	QWidget *view = nullptr;
	for (QWidget *widget : QApplication::allWidgets()) {
		if (widget->objectName() == "SchedulerView") view = widget;
	}
	out(QString("VIEWER scheduler=%1").arg(view && view->isVisible() ? 1 : 0));
	for (const char *name : {"Load Scheduler Agent"}) {
		QAction *action = find_action(name);
		out(QString("MENU %1 checked=%2").arg(name).arg(action && action->isChecked() ? 1 : 0));
	}
	for (const char *name : {"Astrometry", "INDIGO Solver"}) {
		QAction *action = find_action(name);
		out(QString("MENU %1 checked=%2").arg(name).arg(action && action->isChecked() ? 1 : 0));
	}
	for (QWidget *widget : QApplication::allWidgets()) {
		QComboBox *combo = qobject_cast<QComboBox *>(widget);
		if (!combo) continue;
		QString tag = combo_tag(combo);
		if (tag.isEmpty()) continue;
		QStringList items;
		for (int i = 0; i < combo->count(); i++) items << combo->itemText(i);
		out(QString("COMBO %1 current='%2' items=[%3]").arg(tag, combo->currentText(), items.join(" | ")));
	}
}

// ---- the Scheduler tab, found by the object names of its widgets

static bool in_scheduler(QWidget *widget) {
	for (QWidget *w = widget; w; w = w->parentWidget()) {
		if (w->objectName() == "SchedulerView" || w->objectName() == "SchedulerControl") return true;
	}
	return false;
}

static QWidget *named(const QString &name) {
	// of widgets with the same name, such as the fields of the task forms of the editor and of the hooks,
	// the one the user sees
	QWidget *found = nullptr;
	for (QWidget *widget : QApplication::allWidgets()) {
		if (widget->objectName() != name) continue;
		if (widget->isVisible()) return widget;
		if (!found) found = widget;
	}
	return found;
}

static QString plain(const QString &html) {
	// an image of a label is an object replacement character in its text
	return QTextDocumentFragment::fromHtml(html).toPlainText().remove(QChar(0xFFFC)).simplified();
}

// the states of the steps of a sequence editor, top to bottom, as their status icons show them
static QString step_states(QWidget *editor) {
	QList<QPair<int, QString>> steps;
	for (QToolButton *button : editor->findChildren<QToolButton *>()) {
		QVariant state = button->property("stepState");
		if (state.isValid()) steps.append(qMakePair(button->mapTo(editor, QPoint(0, 0)).y(), state.toString()));
	}
	// a page that was never shown has no layout: its steps are not in order
	std::stable_sort(steps.begin(), steps.end(), [](const QPair<int, QString> &a, const QPair<int, QString> &b) { return a.first < b.first; });
	QStringList states;
	for (const auto &step : steps) states << step.second;
	return states.join(" ");
}

// SEQ lines: the state of the Sequence tab
static void seq_dump() {
	out("SEQ_DUMP");
	QLabel *status = qobject_cast<QLabel *>(named("SequenceStatus"));
	out(QString("SEQ SequenceStatus %1").arg(status ? plain(status->text()) : QString("?")));
	QProgressBar *progress = qobject_cast<QProgressBar *>(named("SequenceProgress"));
	out(QString("SEQ SequenceProgress %1").arg(progress ? progress->text() : QString("?")));
	QWidget *editor = named("SequenceEditor");
	out(QString("SEQ SequenceSteps %1").arg(editor ? step_states(editor) : QString("?")));
	out("SEQ_END");
}

// SCHED lines: the state, the lists and the editor
static void sched_dump() {
	out("SCHED_DUMP");
	for (const char *name : { "SchedulerState", "SchedulerNow", "SchedulerNext", "SchedulerTonight", "SchedulerEditorTitle", "SchedulerEditorStatus", "SchedulerTaskStatus", "SchedulerTasksOrderLabel" }) {
		QLabel *label = qobject_cast<QLabel *>(named(name));
		out(QString("SCHED %1 %2").arg(name, label ? plain(label->text()) : QString("?")));
	}
	// the tiles of the results, and where the task progress starts: the status above it keeps its height
	QStringList counts;
	for (const char *name : { "SchedulerCountTasks", "SchedulerCountDone", "SchedulerCountFailed", "SchedulerCountOneOffDone", "SchedulerCountOneOffFailed" }) {
		QLabel *label = qobject_cast<QLabel *>(named(name));
		counts << QString("%1=%2").arg(QString(name).mid(14), label ? plain(label->text()) : QString("?"));
	}
	out("SCHED SchedulerCounts " + counts.join(" "));
	QWidget *task_status = named("SchedulerTaskStatus");
	QWidget *panel = task_status ? task_status->parentWidget() : nullptr;
	out(QString("SCHED SchedulerTaskStatusY %1").arg(task_status && panel ? QString::number(task_status->mapTo(panel->window(), QPoint(0, 0)).y()) : QString("?")));
	// the order of the task list: the choice shown and the choices, as the user reads them
	QComboBox *order = qobject_cast<QComboBox *>(named("SchedulerTasksOrder"));
	QStringList orders;
	for (int i = 0; order && i < order->count(); i++) orders << order->itemText(i);
	out(QString("SCHED SchedulerTasksOrder %1").arg(order ? order->currentText() + " | " + orders.join(", ") : QString("?")));
	QLabel *sequence = qobject_cast<QLabel *>(named("SchedulerSequence"));
	out(QString("SCHED SchedulerSequence %1").arg(sequence ? plain(sequence->text()) : QString("?")));
	for (const char *name : { "SchedulerExposure", "SchedulerBatch", "SchedulerProgress" }) {
		QProgressBar *progress = qobject_cast<QProgressBar *>(named(name));
		out(QString("SCHED %1 %2").arg(name, progress ? progress->text() : QString("?")));
	}
	QWidget *chart = named("SchedulerAltitudeChart");
	QString chart_text;
	if (chart) QMetaObject::invokeMethod(chart, "describe", Qt::DirectConnection, Q_RETURN_ARG(QString, chart_text));
	out(QString("SCHED SchedulerChart %1").arg(chart ? chart_text : QString("?")));
	QTabWidget *pages = qobject_cast<QTabWidget *>(named("SchedulerEditorPages"));
	QWidget *editor = named("SchedulerTaskEditor");
	if (editor) out("SCHED EditorSteps " + step_states(editor));
	// the buttons of the scheduler that are drawn in the color of a busy or a failed state
	QWidget *control = named("SchedulerControl");
	QStringList colored;
	for (QPushButton *button : control ? control->findChildren<QPushButton *>() : QList<QPushButton *>()) {
		QString color = button->grab().toImage().pixelColor(5, button->height() / 2).name();
		if (color == "#343422" || color == "#323222") colored << bare(button->text()) + "=busy";
		else if (color == "#342424" || color == "#322424") colored << bare(button->text()) + "=alert";
	}
	out("SCHED SchedulerButtons [" + colored.join(", ") + "]");
	if (pages) {
		QStringList tabs;
		for (int i = 0; i < pages->count(); i++) tabs << QString("%1:%2").arg(pages->tabText(i)).arg(pages->isTabEnabled(i) ? "on" : "off");
		out("SCHED EditorTabs " + tabs.join(" "));
	}
	QPlainTextEdit *task_text = qobject_cast<QPlainTextEdit *>(named("SchedulerEditorText"));
	if (task_text) out(QString("SCHED EditorText %1").arg(task_text->isReadOnly() ? "read only" : "editable"));
	// the choices of the Settings page by their item names
	for (const char *name : { "SchedulerNight", "SchedulerStrategy", "SchedulerSafetyMissing" }) {
		QComboBox *combo = qobject_cast<QComboBox *>(named(name));
		if (combo && !combo->isHidden()) out(QString("SCHED %1 %2 %3").arg(name, combo->currentData().toString(), combo->isEnabled() ? "on" : "off"));
	}
	// the observation data switches by their item names, a hidden one is not in it
	for (const char *item : { "OBJECT", "FITS", "FOLDER", "PROJECT" }) {
		QCheckBox *check = qobject_cast<QCheckBox *>(named(QString("SchedulerData_") + item));
		if (check && !check->isHidden()) out(QString("SCHED Data %1 %2").arg(item, check->isChecked() ? "on" : "off"));
	}
	// the base subfolder of the task folders: its label, its text and its placeholder
	QLabel *data_dir_label = qobject_cast<QLabel *>(named("SchedulerDataDirLabel"));
	QLineEdit *data_dir = qobject_cast<QLineEdit *>(named("SchedulerDataDir"));
	if (data_dir_label && data_dir) out(QString("SCHED SchedulerDataDir %1 %2 | %3").arg(data_dir_label->text(), data_dir->text(), data_dir->placeholderText()));
	// the hooks of the Hooks page as they show them
	for (const char *hook : { "STARTUP", "SHUTDOWN", "NIGHT_START", "NIGHT_END", "IDLE", "RESUME", "UNSAFE", "SAFE", "DEFAULTS" }) {
		QComboBox *combo = qobject_cast<QComboBox *>(named(QString("SchedulerHook_") + hook));
		if (combo && !combo->isHidden()) out(QString("SCHED Hook %1 %2").arg(hook, combo->currentText()));
	}
	// the settings of the agent, a hidden one is not in it
	QList<QDoubleSpinBox *> settings;
	for (QWidget *widget : QApplication::allWidgets()) {
		QDoubleSpinBox *spin = qobject_cast<QDoubleSpinBox *>(widget);
		if (spin && spin->objectName().startsWith("SchedulerSetting_") && !spin->isHidden()) settings.append(spin);
	}
	std::sort(settings.begin(), settings.end(), [](QDoubleSpinBox *a, QDoubleSpinBox *b) { return a->objectName() < b->objectName(); });
	for (QDoubleSpinBox *spin : settings) {
		out(QString("SCHED Setting %1 %2 %3").arg(spin->objectName().mid(17), spin->text(), spin->isEnabled() ? "on" : "off"));
	}
	// the estimate durations of the agent, with the labels of the agent
	QList<QDoubleSpinBox *> durations;
	for (QWidget *widget : QApplication::allWidgets()) {
		QDoubleSpinBox *spin = qobject_cast<QDoubleSpinBox *>(widget);
		if (spin && spin->objectName().startsWith("SchedulerDuration_") && !spin->isHidden()) durations.append(spin);
	}
	std::sort(durations.begin(), durations.end(), [](QDoubleSpinBox *a, QDoubleSpinBox *b) { return a->objectName() < b->objectName(); });
	for (QDoubleSpinBox *spin : durations) {
		QString name = spin->objectName().mid(18);
		QLabel *label = qobject_cast<QLabel *>(named("SchedulerDurationLabel_" + name));
		out(QString("SCHED Duration %1 %2 %3 | %4").arg(name, spin->text(), spin->isEnabled() ? "on" : "off", label ? label->text() : QString("?")));
	}
	QLabel *durations_title = qobject_cast<QLabel *>(named("SchedulerDurationsTitle"));
	out(QString("SCHED DurationsTitle %1").arg(durations_title ? (durations_title->isHidden() ? "hidden" : "shown") : "?"));
	// the Tasks tab shows the list or the editor in its place
	QStackedWidget *tasks_stack = qobject_cast<QStackedWidget *>(named("SchedulerTasksStack"));
	QTabWidget *sched_tabs = qobject_cast<QTabWidget *>(named("SchedulerTabs"));
	out(QString("SCHED TasksView %1").arg(tasks_stack ? (tasks_stack->currentWidget() == editor ? "editor" : "list") : "?"));
	out(QString("SCHED CurrentTab %1").arg(sched_tabs ? sched_tabs->tabText(sched_tabs->currentIndex()) : QString("?")));
	out(QString("SCHED TabNames %1").arg([&]() { QStringList names; for (int i = 0; sched_tabs && i < sched_tabs->count(); i++) names.append(sched_tabs->tabText(i)); return names.join(", "); }()));
	QAbstractButton *back = qobject_cast<QAbstractButton *>(named("SchedulerEditorBack"));
	out(QString("SCHED EditorBack %1 | %2").arg(back ? back->text().trimmed() : QString("?"), back ? back->toolTip() : QString()));
	QWidget *unsaved = named("SchedulerUnsavedBar");
	QLabel *unsaved_label = qobject_cast<QLabel *>(named("SchedulerUnsavedLabel"));
	out(QString("SCHED UnsavedBar %1 | %2").arg(unsaved ? (unsaved->isHidden() ? "hidden" : "shown") : "?", unsaved_label ? unsaved_label->text() : QString()));
	// the tab whose page has the bar: it goes with the list that is shown
	QString unsaved_tab = "?";
	for (int i = 0; unsaved && sched_tabs && i < sched_tabs->count(); i++) {
		if (sched_tabs->widget(i)->isAncestorOf(unsaved)) unsaved_tab = sched_tabs->tabText(i);
	}
	out(QString("SCHED UnsavedBarTab %1").arg(unsaved_tab));
	// whether the task of the editor differs from the one in the scheduler, without the LED
	QLabel *edit_state = qobject_cast<QLabel *>(named("SchedulerEditorState"));
	out("SCHED EditorState " + (edit_state ? edit_state->text().remove(QRegularExpression("<[^>]*>")).trimmed() : QString("?")));
	out(QString("SCHED EditorMode %1").arg(pages ? (pages->currentWidget() == named("SchedulerEditorText") ? "text" : "visual") : "?"));
	out(QString("SCHED EditorPage %1").arg(pages ? pages->tabText(pages->currentIndex()) : QString("?")));
	// the header card of the steps of the task; the Sequence tab has one too, always hidden
	QWidget *header = editor ? editor->findChild<QWidget *>("IndigoSequenceHeader") : nullptr;
	QLabel *header_title = editor ? editor->findChild<QLabel *>("IndigoSequenceHeaderTitle") : nullptr;
	QLabel *header_details = editor ? editor->findChild<QLabel *>("IndigoSequenceHeaderDetails") : nullptr;
	if (header && header_title && header_details) {
		out(QString("SCHED StepsHeader %1 | %2").arg(header->parentWidget()->isVisibleTo(header->window()) ? header_title->text() : QString("hidden"), plain(header_details->text())));
	}
	for (const char *name : { "SchedulerTasks", "SchedulerPlan", "SchedulerHistory" }) {
		QTreeWidget *tree = qobject_cast<QTreeWidget *>(named(name));
		for (int i = 0; tree && i < tree->topLevelItemCount(); i++) {
			// the header of a group of the task list ordered by state, a caption and no row
			if (tree->topLevelItem(i)->data(0, Qt::UserRole + 5).toBool()) {
				// one without a task that passes the filter is not shown
				if (tree->topLevelItem(i)->isHidden()) continue;
				out(QString("SCHED %1Group %2").arg(name, tree->topLevelItem(i)->text(0)));
				continue;
			}
			QStringList columns;
			for (int c = 0; c < tree->columnCount(); c++) columns << tree->topLevelItem(i)->text(c);
			out(QString("SCHED %1 %2").arg(name, columns.join(" | ")));
			// a task of a folded group or hidden by the filter by its name, a row of the history hidden by the filter by its ID
			if (tree->topLevelItem(i)->isHidden()) out(QString("SCHED %1Hidden %2").arg(name, tree->topLevelItem(i)->text(QString(name) == "SchedulerHistory" ? 3 : 1)));
		}
		// the selected row: its task name and its ID
		// a list without a selection has a current row after a click, which is not shown
		QTreeWidgetItem *current = tree && tree->currentItem() && tree->currentItem()->isSelected() ? tree->currentItem() : nullptr;
		if (tree) out(QString("SCHED %1Selected %2").arg(name, current ? current->data(0, Qt::UserRole + 4).toString() + " | " + current->data(0, Qt::UserRole).toString() : QString("none")));
	}
	QWidget *manage = named("SchedulerManage");
	out(QString("SCHED Manage %1").arg(manage ? (manage->isEnabled() ? "on" : "off") : "?"));
	out("SCHED_END");
}

static QTableView *named_table(const QString &name) {
	QTableView *table = qobject_cast<QTableView *>(named(name));
	if (!table) out("ERROR no table " + name);
	return table;
}

static QWidget *open_popup() {
	// the offscreen platform may have no active popup: a visible menu is the popup
	if (QWidget *popup = QApplication::activePopupWidget()) return popup;
	for (QWidget *widget : QApplication::topLevelWidgets()) {
		if (qobject_cast<QMenu *>(widget) && widget->isVisible()) return widget;
	}
	return nullptr;
}

static void run(const QString &line) {
	QString cmd = line.section(' ', 0, 0);
	QString arg = line.section(' ', 1);
	if (cmd == "quit") {
		// quit: AIN exits as from its menu, after the commands of this pass, the window is taken apart
		QTimer::singleShot(0, qApp, &QCoreApplication::quit);
	} else if (cmd == "worker") {
		// worker SECONDS: a task of AIN's pool of workers that runs that long, as the workers of AIN do; when it ends it
		// reports WORKER done window=alive, or window=gone when the window was taken apart before it ended
		QPointer<QWidget> window;
		for (QWidget *widget : QApplication::topLevelWidgets()) {
			if (QString(widget->metaObject()->className()) == "ImagerWindow") window = widget;
		}
		unsigned long ms = (unsigned long)(arg.toDouble() * 1000);
		QThreadPool::globalInstance()->start([window, ms]() {
			QThread::msleep(ms);
			out(QString("WORKER done window=%1").arg(window.isNull() ? "gone" : "alive"));
		});
		out("WORKER started");
	} else if (cmd == "next_file") {
		// next_file PATH: the answer of the next file dialog, for one opened by a button or a menu
		next_file = arg;
	} else if (cmd == "click") {
		QAction *action = find_action(arg);
		if (action) action->trigger();
		else out("ERROR no action " + arg);
	} else if (cmd == "tooltip") {
		QAction *action = find_action(arg);
		out("TOOLTIP " + (action ? action->toolTip() : QString()));
	} else if (cmd == "button") {
		QPushButton *button = find_button(arg);
		if (button) button->click();
		else out("ERROR no button " + arg);
	} else if (cmd == "upload") {
		next_file = arg;
		QPushButton *button = find_button("Solve");
		if (button) button->click();
		else out("ERROR no Solve button");
	} else if (cmd == "enabled") {
		QPushButton *button = find_button(arg);
		if (button) out(QString("ENABLED %1 %2").arg(arg).arg(button->isEnabled() ? 1 : 0));
		else out("ERROR no button " + arg);
	} else if (cmd == "open") {
		next_file = arg;
		QAction *action = find_action("Open Image...");
		if (action) action->trigger();
		else out("ERROR no Open Image action");
	} else if (cmd == "loadseq") {
		next_file = arg;
		// the one of the Sequence tab, the task editor of the scheduler has one too
		QWidget *editor = named("SequenceEditor");
		for (QToolButton *button : editor ? editor->findChildren<QToolButton *>() : QList<QToolButton *>()) {
			if (button->toolTip() == "Load sequence from file") {
				button->click();
				return;
			}
		}
		out("ERROR no load sequence button");
	} else if (cmd == "source") {
		QComboBox *combo = find_combo("SOURCE");
		int index = combo ? combo->findText(arg) : -1;
		if (index >= 0) combo->setCurrentIndex(index);
		else out("ERROR no source " + arg);
	} else if (cmd == "tab") {
		// the tabs of the scheduler first when it is shown: "Settings" is also a tab of the Focus tab
		QTabWidget *scheduler_tabs = qobject_cast<QTabWidget *>(named("SchedulerTabs"));
		if (scheduler_tabs && !scheduler_tabs->isVisible()) scheduler_tabs = nullptr;
		for (int i = 0; scheduler_tabs && i < scheduler_tabs->count(); i++) {
			if (scheduler_tabs->tabText(i) == arg) {
				// as a click: a click on the shown Tasks tab returns from the editor to the list
				emit scheduler_tabs->tabBarClicked(i);
				scheduler_tabs->setCurrentIndex(i);
				return;
			}
		}
		// a shown tab widget first: the Focus and the Guide tabs both have a Statistics and a Settings tab
		QList<QTabWidget *> tab_widgets;
		for (QWidget *widget : QApplication::allWidgets()) {
			if (QTabWidget *tabs = qobject_cast<QTabWidget *>(widget)) tab_widgets.append(tabs);
		}
		std::stable_sort(tab_widgets.begin(), tab_widgets.end(), [](QTabWidget *a, QTabWidget *b) { return a->isVisible() > b->isVisible(); });
		for (QTabWidget *tabs : tab_widgets) {
			for (int i = 0; i < tabs->count(); i++) {
				if (bare(tabs->tabText(i)) == arg) {
					// a user can not select a hidden tab
					if (tab_hidden(tabs, i)) {
						out("HIDDEN tab " + arg);
						return;
					}
					tabs->setCurrentIndex(i);
					return;
				}
			}
		}
		// a tab bar of its own, like the pages of the scheduler task editor
		for (QWidget *widget : QApplication::allWidgets()) {
			QTabBar *bar = qobject_cast<QTabBar *>(widget);
			if (!bar || qobject_cast<QTabWidget *>(bar->parentWidget())) continue;
			for (int i = 0; i < bar->count(); i++) {
				if (bare(bar->tabText(i)) == arg) {
					bar->setCurrentIndex(i);
					return;
				}
			}
		}
		out("ERROR no tab " + arg);
	} else if (cmd == "tool_key") {
		// Ctrl+Tab or Ctrl+Shift+Tab on the tool tabs, as a user steps through them
		QTabWidget *tabs = tool_tabs();
		Qt::KeyboardModifiers modifiers = Qt::ControlModifier;
		int key = Qt::Key_Tab;
		if (arg == "ctrl+shift+tab") {
			modifiers |= Qt::ShiftModifier;
			key = Qt::Key_Backtab;
		} else if (arg != "ctrl+tab") {
			out("ERROR no key " + arg);
			return;
		}
		if (tabs) {
			QKeyEvent press(QEvent::KeyPress, key, modifiers);
			QApplication::sendEvent(tabs, &press);
		} else {
			out("ERROR no tool tabs");
		}
	} else if (cmd == "dump") {
		dump();
	} else if (cmd == "seq_dump") {
		seq_dump();
	} else if (cmd == "sched_dump") {
		sched_dump();
	} else if (cmd == "sched_click" || cmd == "sched_press") {
		// a push or tool button of the Scheduler tab by its text or tooltip; sched_press
		// clicks it from the event loop, for a button that opens a menu: the menu loop
		// can not run the poll timer it was clicked from. The button the user sees comes
		// first: New is on the task list and in the editor that takes its place.
		QList<QAbstractButton *> matches;
		for (QWidget *widget : QApplication::allWidgets()) {
			QAbstractButton *button = qobject_cast<QAbstractButton *>(widget);
			if (button && in_scheduler(button) && (bare(button->text()) == arg || button->toolTip() == arg)) matches.append(button);
		}
		// of two on the same page the enabled one: the target and the orbit both have "precise"
		std::stable_sort(matches.begin(), matches.end(), [](QAbstractButton *a, QAbstractButton *b) {
			if (a->isVisible() != b->isVisible()) return a->isVisible();
			return a->isEnabled() && !b->isEnabled();
		});
		for (QAbstractButton *button : matches) {
			{
				if (!button->isEnabled()) out("DISABLED " + arg);
				else if (cmd == "sched_press") QTimer::singleShot(0, button, &QAbstractButton::click);
				else button->click();
				return;
			}
		}
		out("ERROR no scheduler button " + arg);
	} else if (cmd == "sched_header_click") {
		// a double click on the header card of the steps
		QWidget *editor = named("SchedulerTaskEditor");
		QWidget *header = editor ? editor->findChild<QWidget *>("IndigoSequenceHeader") : nullptr;
		if (header) {
			QPoint center = header->rect().center();
			QMouseEvent press(QEvent::MouseButtonDblClick, center, header->mapToGlobal(center), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
			QApplication::sendEvent(header, &press);
		} else {
			out("ERROR no header card");
		}
	} else if (cmd == "sched_fold") {
		// sched_fold GROUP: a click on the header of a group of the task list, as the user folds or unfolds it
		QTreeWidget *tree = qobject_cast<QTreeWidget *>(named("SchedulerTasks"));
		for (int i = 0; tree && i < tree->topLevelItemCount(); i++) {
			QTreeWidgetItem *item = tree->topLevelItem(i);
			if (item->data(0, Qt::UserRole + 5).toBool() && item->data(0, Qt::UserRole).toString() == arg) {
				tree->scrollToItem(item);
				QPoint center = tree->visualItemRect(item).center();
				QMouseEvent press(QEvent::MouseButtonPress, center, tree->viewport()->mapToGlobal(center), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
				QApplication::sendEvent(tree->viewport(), &press);
				return;
			}
		}
		out("ERROR no task group " + arg);
	} else if (cmd == "sched_history_filter") {
		// sched_history_filter [TEXT]: the text of the filter of the history, as the user types it
		QLineEdit *filter = qobject_cast<QLineEdit *>(named("SchedulerHistoryFilter"));
		if (filter) filter->setText(arg);
		else out("ERROR no history filter");
	} else if (cmd == "sched_tasks_filter") {
		// sched_tasks_filter [TEXT]: the text of the filter of the task list, as the user types it
		QLineEdit *filter = qobject_cast<QLineEdit *>(named("SchedulerTasksFilter"));
		if (filter) filter->setText(arg);
		else out("ERROR no tasks filter");
	} else if (cmd == "sched_page") {
		// a page of the task editor, as the user picks its tab
		QTabWidget *pages = qobject_cast<QTabWidget *>(named("SchedulerEditorPages"));
		for (int i = 0; pages && i < pages->count(); i++) {
			if (pages->tabText(i) == arg) {
				pages->setCurrentIndex(i);
				return;
			}
		}
		out("ERROR no editor page " + arg);
	} else if (cmd == "sched_select" || cmd == "sched_edit") {
		// by the NAME column of the task list
		QTreeWidget *tree = qobject_cast<QTreeWidget *>(named("SchedulerTasks"));
		for (int i = 0; tree && i < tree->topLevelItemCount(); i++) {
			if (tree->topLevelItem(i)->text(1) == arg) {
				tree->setCurrentItem(tree->topLevelItem(i));
				if (cmd == "sched_edit") emit tree->itemActivated(tree->topLevelItem(i), 0);
				return;
			}
		}
		out("ERROR no scheduler task " + arg);
	} else if (cmd == "sched_tip") {
		// sched_tip LIST NAME: the tooltip of the last row of the task in SchedulerTasks, SchedulerPlan or SchedulerHistory, on one line
		QTreeWidget *tree = qobject_cast<QTreeWidget *>(named(arg.section(' ', 0, 0)));
		for (int i = tree ? tree->topLevelItemCount() - 1 : -1; i >= 0; i--) {
			if (tree->topLevelItem(i)->data(0, Qt::UserRole + 4).toString() == arg.section(' ', 1)) {
				out("SCHED_TIP " + tree->topLevelItem(i)->toolTip(0));
				return;
			}
		}
		out("ERROR no scheduler row " + arg);
	} else if (cmd == "sched_menu") {
		// the context menu of a row of the task list by its NAME column, as the user right clicks it;
		// it opens from the event loop, its loop runs the poll timer, popup_pick picks from it
		QTreeWidget *tree = qobject_cast<QTreeWidget *>(named("SchedulerTasks"));
		for (int i = 0; tree && i < tree->topLevelItemCount(); i++) {
			QTreeWidgetItem *item = tree->topLevelItem(i);
			if (item->text(1) == arg) {
				QPoint pos = tree->visualItemRect(item).center();
				QTimer::singleShot(0, tree, [tree, pos]() { emit tree->customContextMenuRequested(pos); });
				return;
			}
		}
		out("ERROR no scheduler task " + arg);
	} else if (cmd == "popup_pick") {
		// an item of the open menu by its text, as the user clicks it
		QMenu *menu = qobject_cast<QMenu *>(open_popup());
		if (!menu) {
			out("ERROR no popup");
			return;
		}
		// "Use as hook > Idle" picks from a submenu
		QString text = arg;
		while (text.contains(" > ")) {
			QString parent = text.section(" > ", 0, 0);
			text = text.section(" > ", 1);
			QMenu *sub = nullptr;
			for (QAction *action : menu->actions()) {
				if (action->menu() && bare(action->text()) == parent) sub = action->menu();
			}
			if (!sub) {
				out("ERROR no submenu " + parent);
				return;
			}
			menu->close();
			menu = sub;
		}
		for (QAction *action : menu->actions()) {
			if (bare(action->text()) == text) {
				if (!action->isEnabled()) {
					out("DISABLED " + arg);
					return;
				}
				menu->close();
				action->trigger();
				return;
			}
		}
		out("ERROR no menu item " + arg);
	} else if (cmd == "sched_history_click" || cmd == "sched_history_double_click") {
		// the mouse on the newest run of a task in the history, which has to be the tab shown
		QTreeWidget *tree = qobject_cast<QTreeWidget *>(named("SchedulerHistory"));
		for (int i = tree && tree->isVisible() ? tree->topLevelItemCount() - 1 : -1; i >= 0; i--) {
			QTreeWidgetItem *item = tree->topLevelItem(i);
			if (item->isHidden() || item->data(0, Qt::UserRole + 4).toString() != arg) continue;
			tree->scrollToItem(item);
			QPoint center = tree->visualItemRect(item).center(), global = tree->viewport()->mapToGlobal(center);
			QList<QEvent::Type> events = { QEvent::MouseButtonPress, QEvent::MouseButtonRelease };
			if (cmd == "sched_history_double_click") events << QEvent::MouseButtonDblClick << QEvent::MouseButtonRelease;
			for (QEvent::Type type : events) {
				QMouseEvent event(type, center, global, Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
				QApplication::sendEvent(tree->viewport(), &event);
			}
			return;
		}
		out("ERROR no history run shown of " + arg);
	} else if (cmd == "sched_history_edit") {
		// double clicks the newest run of a task in the history
		QTreeWidget *tree = qobject_cast<QTreeWidget *>(named("SchedulerHistory"));
		// the history is oldest first, the newest run is the last one
		for (int i = tree ? tree->topLevelItemCount() - 1 : -1; i >= 0; i--) {
			if (tree->topLevelItem(i)->data(0, Qt::UserRole + 4).toString() == arg) {
				tree->setCurrentItem(tree->topLevelItem(i));
				emit tree->itemActivated(tree->topLevelItem(i), 0);
				return;
			}
		}
		out("ERROR no history run of " + arg);
	} else if (cmd == "sched_deselect") {
		// sched_deselect [plan]: Escape in the task list or in the night plan, as the user clears the selection
		QTreeWidget *tree = qobject_cast<QTreeWidget *>(named(arg == "plan" ? "SchedulerPlan" : "SchedulerTasks"));
		if (!tree) {
			out("ERROR no scheduler list " + arg);
			return;
		}
		QKeyEvent press(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
		QApplication::sendEvent(tree, &press);
	} else if (cmd == "sched_plan_select") {
		// sched_plan_select TASK [REPEAT]: a run of the night plan by its task, the first one or the one with that REPEAT column
		QTreeWidget *tree = qobject_cast<QTreeWidget *>(named("SchedulerPlan"));
		QString task = arg.section(' ', 0, 0), run = arg.section(' ', 1);
		for (int i = 0; tree && i < tree->topLevelItemCount(); i++) {
			QTreeWidgetItem *item = tree->topLevelItem(i);
			if (item->text(4) == task && (run.isEmpty() || item->text(8) == run)) {
				tree->setCurrentItem(item);
				return;
			}
		}
		out("ERROR no night plan run " + arg);
	} else if (cmd == "sched_hook") {
		// sched_hook ITEM task: the hook choice of the Settings page, as the user picks it
		QComboBox *combo = qobject_cast<QComboBox *>(named("SchedulerHook_" + arg.section(' ', 0, 0)));
		if (!combo) {
			out("ERROR no hook " + arg);
			return;
		}
		int index = combo->findText(arg.section(' ', 1));
		if (index < 0) {
			out("ERROR no hook choice " + arg);
			return;
		}
		combo->setCurrentIndex(index);
		emit combo->activated(index);
	} else if (cmd == "sched_setting") {
		// sched_setting ITEM value: a setting of the Settings page, as the user types it
		QDoubleSpinBox *spin = qobject_cast<QDoubleSpinBox *>(named("SchedulerSetting_" + arg.section(' ', 0, 0)));
		if (!spin || spin->isHidden()) {
			out("ERROR no setting " + arg);
			return;
		}
		spin->setValue(arg.section(' ', 1).toDouble());
	} else if (cmd == "sched_duration") {
		// sched_duration ITEM value: an estimate duration of the Settings page, as the user types it
		QDoubleSpinBox *spin = qobject_cast<QDoubleSpinBox *>(named("SchedulerDuration_" + arg.section(' ', 0, 0)));
		if (!spin || spin->isHidden()) {
			out("ERROR no duration " + arg);
			return;
		}
		spin->setValue(arg.section(' ', 1).toDouble());
	} else if (cmd == "sched_choose") {
		// sched_choose NAME ITEM: the choice of a combo box by its object name and item name, as the user picks it
		QComboBox *combo = qobject_cast<QComboBox *>(named(arg.section(' ', 0, 0)));
		int index = combo ? combo->findData(arg.section(' ', 1)) : -1;
		if (index < 0) {
			out("ERROR no choice " + arg);
			return;
		}
		combo->setCurrentIndex(index);
		emit combo->activated(index);
	} else if (cmd == "sched_form") {
		// sched_form KEY: a field of the Scheduling page, its check box and its values as shown
		QCheckBox *enable = qobject_cast<QCheckBox *>(named("TaskField_" + arg));
		if (!enable) {
			out("ERROR no field " + arg);
			return;
		}
		QStringList values;
		for (int i = 0; QWidget *widget = named(QString("TaskField_%1_%2").arg(arg).arg(i)); i++) {
			if (QComboBox *combo = qobject_cast<QComboBox *>(widget)) values.append(combo->currentText());
			else if (QAbstractSpinBox *spin = qobject_cast<QAbstractSpinBox *>(widget)) values.append(spin->text());
			else if (QCheckBox *check = qobject_cast<QCheckBox *>(widget)) values.append(check->text() + (check->isChecked() ? ":on" : ":off"));
			else if (QLineEdit *edit = qobject_cast<QLineEdit *>(widget)) values.append(edit->text());
			else if (QLabel *label = qobject_cast<QLabel *>(widget)) values.append(label->text());
			if (!widget->isEnabled()) values.last() += "(disabled)";
		}
		out(QString("FORM %1 %2 %3 %4 | %5 | %6").arg(arg, enable->text(), enable->isChecked() ? "on" : "off", enable->isEnabled() ? "enabled" : "disabled", values.join(" | "), enable->toolTip().section('\n', 0, 0)));
	} else if (cmd == "sched_form_set") {
		// sched_form_set KEY N VALUE: the Nth value of a field of the Scheduling page, as the user sets it
		QWidget *widget = named(QString("TaskField_%1_%2").arg(arg.section(' ', 0, 0), arg.section(' ', 1, 1)));
		QString value = arg.section(' ', 2);
		if (QComboBox *combo = qobject_cast<QComboBox *>(widget)) {
			int index = combo->findText(value);
			if (combo->isEditable()) combo->setEditText(value);
			else if (index < 0) out("ERROR no choice " + arg);
			else combo->setCurrentIndex(index);
		} else if (QDoubleSpinBox *spin = qobject_cast<QDoubleSpinBox *>(widget)) {
			spin->setValue(value.toDouble());
		} else if (QSpinBox *spin = qobject_cast<QSpinBox *>(widget)) {
			spin->setValue(value.toInt());
		} else if (QLineEdit *edit = qobject_cast<QLineEdit *>(widget)) {
			edit->setText(value);
			emit edit->textEdited(value);
			emit edit->editingFinished();
		} else {
			out("ERROR no value " + arg);
		}
	} else if (cmd == "rows") {
		// rows NAME: ROW y height x class text, the visible children of the widget NAME top to bottom, to measure the
		// spacing; rows ^NAME: those of the parent of NAME
		QWidget *parent = arg.startsWith("^") ? named(arg.mid(1)) : named(arg);
		if (parent && arg.startsWith("^")) parent = parent->parentWidget();
		if (!parent) {
			out("ERROR no widget " + arg);
			return;
		}
		QList<QWidget *> children;
		for (QWidget *child : parent->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) {
			if (child->isVisible()) children.append(child);
		}
		std::stable_sort(children.begin(), children.end(), [](QWidget *a, QWidget *b) { return a->y() < b->y() || (a->y() == b->y() && a->x() < b->x()); });
		for (QWidget *child : children) {
			QString text;
			if (QLabel *label = qobject_cast<QLabel *>(child)) text = plain(label->text());
			else if (QAbstractButton *button = qobject_cast<QAbstractButton *>(child)) text = bare(button->text());
			else if (QProgressBar *progress = qobject_cast<QProgressBar *>(child)) text = progress->text();
			out(QString("ROW %1 %2 %3 %4 %5").arg(child->y()).arg(child->height()).arg(child->x()).arg(child->metaObject()->className(), text.left(30)));
		}
		out("ROWS_END");
	} else if (cmd == "widget") {
		// widget NAME: WIDGET NAME enabled=0|1 visible=0|1 then what the user sees in it: the text of a spin box,
		// a label or a button, a button checked or not, the choice and the items of a combo box, the size of
		// the image of a view
		QWidget *widget = named(arg);
		if (!widget) {
			out("ERROR no widget " + arg);
			return;
		}
		QString shown;
		if (QAbstractSpinBox *spin = qobject_cast<QAbstractSpinBox *>(widget)) {
			shown = "value=" + spin->text().trimmed();
		} else if (QComboBox *combo = qobject_cast<QComboBox *>(widget)) {
			QStringList items;
			for (int i = 0; i < combo->count(); i++) items << combo->itemText(i);
			shown = QString("current='%1' items=[%2]").arg(combo->currentText(), items.join(" | "));
		} else if (QLabel *label = qobject_cast<QLabel *>(widget)) {
			shown = "text=" + plain(label->text());
		} else if (QLineEdit *edit = qobject_cast<QLineEdit *>(widget)) {
			shown = "text=" + edit->text();
		} else if (QListWidget *list = qobject_cast<QListWidget *>(widget)) {
			QStringList items;
			for (int i = 0; i < list->count(); i++) items << list->item(i)->text();
			shown = QString("count=%1 current='%2' items=[%3]").arg(list->count()).arg(list->currentItem() ? list->currentItem()->text() : QString(), items.join(" | "));
		} else if (QCheckBox *box = qobject_cast<QCheckBox *>(widget)) {
			// a check box can also be partly checked, while a change is underway
			int state = box->checkState() == Qt::Checked ? 1 : box->checkState() == Qt::PartiallyChecked ? 2 : 0;
			shown = QString("text=%1 checked=%2").arg(bare(box->text())).arg(state);
		} else if (QAbstractButton *button = qobject_cast<QAbstractButton *>(widget)) {
			shown = QString("text=%1 checked=%2").arg(bare(button->text())).arg(button->isChecked() ? 1 : 0);
		} else if (QProgressBar *progress = qobject_cast<QProgressBar *>(widget)) {
			shown = "text=" + progress->text();
		} else {
			// a view of an image: the size of the largest picture in its scene, 0x0 with none
			QSize size(0, 0);
			for (QGraphicsView *view : widget->findChildren<QGraphicsView *>()) {
				for (QGraphicsItem *item : view->scene() ? view->scene()->items() : QList<QGraphicsItem *>()) {
					QGraphicsPixmapItem *picture = dynamic_cast<QGraphicsPixmapItem *>(item);
					if (picture && picture->pixmap().width() * picture->pixmap().height() > size.width() * size.height()) size = picture->pixmap().size();
				}
			}
			shown = QString("image=%1x%2").arg(size.width()).arg(size.height());
		}
		out(QString("WIDGET %1 enabled=%2 visible=%3 %4").arg(arg).arg(widget->isEnabled() ? 1 : 0).arg(widget->isVisible() ? 1 : 0).arg(shown));
	} else if (cmd == "pick") {
		// pick NAME TEXT: the choice of a named combo box, as the user picks it
		QComboBox *combo = qobject_cast<QComboBox *>(named(arg.section(' ', 0, 0)));
		QString text = arg.section(' ', 1);
		int index = combo ? combo->findText(text) : -1;
		if (index < 0) {
			out("ERROR no choice " + arg);
		} else if (!combo->isEnabled()) {
			out("DISABLED " + arg);
		} else {
			combo->setCurrentIndex(index);
			emit combo->activated(index);
		}
	} else if (cmd == "press" || cmd == "press_later") {
		// press NAME: a named button, as the user clicks it; press_later clicks it from the event loop,
		// for a button that opens a dialog: the loop of the dialog runs the poll timer, the commands go on in it
		QAbstractButton *button = qobject_cast<QAbstractButton *>(named(arg));
		if (!button) out("ERROR no button " + arg);
		else if (!button->isEnabled()) out("DISABLED " + arg);
		else if (cmd == "press_later") QTimer::singleShot(0, button, &QAbstractButton::click);
		else button->click();
	} else if (cmd == "type") {
		// type NAME TEXT: a named text field, as the user types the text in it
		QLineEdit *edit = qobject_cast<QLineEdit *>(named(arg.section(' ', 0, 0)));
		QString text = arg.section(' ', 1);
		if (!edit) out("ERROR no field " + arg);
		else if (!edit->isEnabled()) out("DISABLED " + arg);
		else {
			edit->setText(text);
			emit edit->textEdited(text);
		}
	} else if (cmd == "enter") {
		// enter NAME: Enter in a named text field
		QLineEdit *edit = qobject_cast<QLineEdit *>(named(arg));
		if (edit) emit edit->returnPressed();
		else out("ERROR no field " + arg);
	} else if (cmd == "select") {
		// select NAME TEXT: the first item of a named list that has the text, as the user clicks it
		QListWidget *list = qobject_cast<QListWidget *>(named(arg.section(' ', 0, 0)));
		QString text = arg.section(' ', 1);
		for (int i = 0; list && i < list->count(); i++) {
			if (list->item(i)->text().contains(text)) {
				list->setCurrentItem(list->item(i));
				emit list->itemClicked(list->item(i));
				return;
			}
		}
		out("ERROR no list item " + arg);
	} else if (cmd == "hold" || cmd == "release") {
		// hold NAME, release NAME: a named button pressed and kept down, and let go
		QAbstractButton *button = qobject_cast<QAbstractButton *>(named(arg));
		if (!button) out("ERROR no button " + arg);
		else if (!button->isEnabled()) out("DISABLED " + arg);
		else if (cmd == "hold") {
			button->setDown(true);
			emit button->pressed();
		} else {
			button->setDown(false);
			emit button->released();
		}
	} else if (cmd == "toggle") {
		// toggle NAME on|off: a named check box, clicked by the user when it is not in that state yet
		QAbstractButton *box = qobject_cast<QAbstractButton *>(named(arg.section(' ', 0, 0)));
		bool on = arg.section(' ', 1) == "on";
		if (!box) out("ERROR no check box " + arg);
		else if (!box->isEnabled()) out("DISABLED " + arg);
		else if (box->isChecked() != on) box->click();
	} else if (cmd == "sched_combo") {
		// sched_combo FROM TO: the choice of a combo box of the scheduler showing FROM, as the user picks it
		// FROM may have spaces, as "Target type"
		for (QWidget *widget : QApplication::allWidgets()) {
			QComboBox *combo = qobject_cast<QComboBox *>(widget);
			if (!combo || !in_scheduler(combo) || !combo->isVisible() || !arg.startsWith(combo->currentText() + " ")) continue;
			int index = combo->findText(arg.mid(combo->currentText().size() + 1));
			if (index < 0) continue;
			combo->setCurrentIndex(index);
			emit combo->activated(index);
			return;
		}
		out("ERROR no combo " + arg);
	} else if (cmd == "steps_menu" || cmd == "drop_line") {
		// steps_menu EDITOR N: the context menu of the steps of the editor (SequenceEditor or SchedulerTaskEditor)
		// opened between step N - 1 and step N, as the user right clicks the gap; popup_pick picks from it.
		// drop_line EDITOR: where the line of the drop indicator is, against the steps
		QString name = arg.section(' ', 0, 0);
		int index = arg.section(' ', 1, 1).toInt();
		QWidget *editor = named(name);
		QWidget *sequence = nullptr;
		if (editor && editor->inherits("IndigoSequence")) sequence = editor;
		for (QWidget *widget : editor && !sequence ? editor->findChildren<QWidget *>() : QList<QWidget *>()) {
			if (widget->inherits("IndigoSequence")) sequence = widget;
		}
		if (!sequence) {
			out("ERROR no steps in " + name);
			return;
		}
		QList<QWidget *> steps;
		for (QWidget *widget : sequence->findChildren<QWidget *>()) {
			if (widget->inherits("IndigoSequenceItem") && !widget->parentWidget()->inherits("IndigoSequenceItem") && !widget->isHidden()) steps.append(widget);
		}
		std::sort(steps.begin(), steps.end(), [](QWidget *a, QWidget *b) { return a->y() < b->y(); });
		if (cmd == "drop_line") {
			QFrame *line = nullptr;
			for (QFrame *frame : sequence->findChildren<QFrame *>(QString(), Qt::FindDirectChildrenOnly)) {
				if (frame->frameShape() == QFrame::HLine) line = frame;
			}
			if (!line || !line->isVisible()) {
				out("DROP_LINE hidden");
				return;
			}
			// the step the line is above, by the middle of the line
			int y = line->geometry().center().y();
			int above = steps.size();
			for (int i = 0; i < steps.size(); i++) {
				if (y < steps[i]->mapTo(sequence, QPoint(0, 0)).y() + steps[i]->height() / 2) {
					above = i;
					break;
				}
			}
			// the colour it is drawn in, in the middle, and the colour beside it
			QImage image = sequence->grab().toImage();
			QPoint center = line->geometry().center();
			QString drawn = QColor(image.pixel(center)).name();
			QString beside = QColor(image.pixel(center.x(), line->geometry().top() - 2)).name();
			out(QString("DROP_LINE before %1 height %2 colour %3 beside %4").arg(above).arg(line->height()).arg(drawn, beside));
			return;
		}
		if (steps.isEmpty()) {
			out("ERROR no steps in " + name);
			return;
		}
		QPoint pos;
		if (index <= 0) pos = steps[0]->mapTo(sequence, QPoint(steps[0]->width() / 2, -1));
		else if (index >= steps.size()) pos = steps.last()->mapTo(sequence, QPoint(steps.last()->width() / 2, steps.last()->height() + 1));
		else pos = steps[index]->mapTo(sequence, QPoint(steps[index]->width() / 2, -1));
		QTimer::singleShot(0, sequence, [sequence, pos]() {
			QContextMenuEvent event(QContextMenuEvent::Mouse, pos, sequence->mapToGlobal(pos));
			QApplication::sendEvent(sequence, &event);
		});
	} else if (cmd == "sched_step_set" || cmd == "sched_step_delete") {
		// the first number of a step of the task editor as a user types it: the step from 0, the
		// value; or a click on the delete button of the step
		int space = arg.indexOf(' ');
		int index = arg.left(space).toInt();
		QWidget *editor = named("SchedulerTaskEditor");
		QList<QWidget *> steps;
		for (QWidget *widget : editor ? editor->findChildren<QWidget *>() : QList<QWidget *>()) {
			if (widget->inherits("IndigoSequenceItem") && !widget->parentWidget()->inherits("IndigoSequenceItem") && !widget->isHidden()) steps.append(widget);
		}
		std::sort(steps.begin(), steps.end(), [](QWidget *a, QWidget *b) { return a->y() < b->y(); });
		if (cmd == "sched_step_delete") {
			QToolButton *remove = nullptr;
			for (QToolButton *button : index >= 0 && index < steps.size() ? steps[index]->findChildren<QToolButton *>() : QList<QToolButton *>()) {
				if (button->text() == QString::fromUtf8("\u2715")) remove = button;
			}
			if (remove) remove->click();
			else out("ERROR no step delete button " + arg);
			return;
		}
		QAbstractSpinBox *spin = index >= 0 && index < steps.size() ? steps[index]->findChild<QAbstractSpinBox *>() : nullptr;
		if (QDoubleSpinBox *box = qobject_cast<QDoubleSpinBox *>(spin)) box->setValue(arg.mid(space + 1).toDouble());
		else if (QSpinBox *box = qobject_cast<QSpinBox *>(spin)) box->setValue(arg.mid(space + 1).toInt());
		else out("ERROR no step number " + arg);
	} else if (cmd == "sched_open") {
		next_file = arg;
		for (QWidget *widget : QApplication::allWidgets()) {
			QToolButton *button = qobject_cast<QToolButton *>(widget);
			if (button && in_scheduler(button) && button->toolTip() == "Open a task file for editing") {
				// the button is in the editor, which a user opens first
				if (!button->isVisible()) out("HIDDEN open task button");
				else button->click();
				return;
			}
		}
		out("ERROR no open task button");
	} else if (cmd == "sched_text") {
		// the text of the editor in text mode, on one line
		QPlainTextEdit *text = qobject_cast<QPlainTextEdit *>(named("SchedulerEditorText"));
		out("SCHED_TEXT " + (text ? text->toPlainText().replace('\n', "\\n") : QString()));
	} else if (cmd == "sched_formats") {
		// the colours the highlighter gives the text of the editor: SCHED_FORMATS line start+length:colour[b] ...,
		// b for bold, a line without any format is left out
		QPlainTextEdit *text = qobject_cast<QPlainTextEdit *>(named("SchedulerEditorText"));
		for (QTextBlock block = text ? text->document()->firstBlock() : QTextBlock(); block.isValid(); block = block.next()) {
			QStringList ranges;
			for (const QTextLayout::FormatRange &range : block.layout()->formats()) {
				ranges << QString("%1+%2:%3%4").arg(range.start).arg(range.length).arg(range.format.foreground().color().name(), range.format.fontWeight() == QFont::Bold ? "b" : "");
			}
			if (!ranges.isEmpty()) out(QString("SCHED_FORMATS %1 %2").arg(block.blockNumber() + 1).arg(ranges.join(" ")));
		}
		out("SCHED_FORMATS_END");
	} else if (cmd == "set_locale") {
		// set_locale NAME LOCALE: the locale of a named widget, as on a system in that language; - for the one of the
		// application again
		QWidget *widget = named(arg.section(' ', 0, 0));
		QString locale = arg.section(' ', 1);
		if (!widget) {
			out("ERROR no widget " + arg);
			return;
		}
		if (locale == "-") widget->unsetLocale();
		else widget->setLocale(QLocale(locale));
	} else if (cmd == "log") {
		QString text;
		QFile file(arg);
		if (find_log(&text) && file.open(QIODevice::WriteOnly | QIODevice::Text)) QTextStream(&file) << text;
	} else if (cmd == "shot") {
		for (QWidget *widget : QApplication::topLevelWidgets()) {
			if (qobject_cast<QMainWindow *>(widget)) widget->grab().save(arg);
		}
	} else if (cmd == "resize") {
		// resize W H: the size of the main window, as for the screenshots of the users guide
		for (QWidget *widget : QApplication::topLevelWidgets()) {
			if (qobject_cast<QMainWindow *>(widget)) widget->resize(arg.section(' ', 0, 0).toInt(), arg.section(' ', 1, 1).toInt());
		}
	} else if (cmd == "widget_shot") {
		// widget_shot NAME FILE: a widget by its object name, with the open menus over it where they are on the screen
		QWidget *widget = named(arg.section(' ', 0, 0));
		if (!widget) {
			out("ERROR no widget " + arg.section(' ', 0, 0));
			return;
		}
		QPixmap pixmap = widget->grab();
		QPainter painter(&pixmap);
		for (QWidget *popup : QApplication::topLevelWidgets()) {
			if (qobject_cast<QMenu *>(popup) && popup->isVisible()) painter.drawPixmap(widget->mapFromGlobal(popup->pos()), popup->grab());
		}
		painter.end();
		pixmap.save(arg.section(' ', 1));
	} else if (cmd == "popup_shot") {
		// the open popup, and the frame width of the frames on it
		QWidget *popup = open_popup();
		if (!popup) {
			out("ERROR no popup");
			return;
		}
		popup->grab().save(arg);
		// the frame of the widget the popup shows, not of the frames inside it
		int frame = -1;
		for (QWidgetAction *action : popup->findChildren<QWidgetAction *>()) {
			if (QFrame *shown = qobject_cast<QFrame *>(action->defaultWidget())) frame = shown->frameWidth();
		}
		out(QString("POPUP frame %1").arg(frame));
	} else if (cmd == "menu_shot") {
		// menu_shot TITLE FILE: a menu of the menu bar by its title, open as the user opens it
		QString title = arg.section(' ', 0, -2);
		QString file = arg.section(' ', -1);
		for (QWidget *widget : QApplication::allWidgets()) {
			QMenu *menu = qobject_cast<QMenu *>(widget);
			if (menu && bare(menu->title()) == title && !menu->parentWidget()) {
				menu->popup(QPoint(0, 0));
				QApplication::processEvents();
				menu->grab().save(file);
				menu->close();
				return;
			}
		}
		out("ERROR no menu " + title);
	} else if (cmd == "popup_close") {
		if (QWidget *popup = open_popup()) popup->close();
	} else if (cmd == "answer") {
		next_answer = arg == "Yes" ? QMessageBox::Yes : QMessageBox::No;
	} else if (cmd == "set") {
		// set NAME VALUE: a named text field or spin box, as the user types in it and leaves it
		QWidget *widget = named(arg.section(' ', 0, 0));
		QString value = arg.section(' ', 1);
		if (QLineEdit *edit = qobject_cast<QLineEdit *>(widget)) {
			edit->setText(value);
			emit edit->editingFinished();
		} else if (QDoubleSpinBox *spin = qobject_cast<QDoubleSpinBox *>(widget)) {
			spin->setValue(value.toDouble());
		} else if (QSpinBox *spin = qobject_cast<QSpinBox *>(widget)) {
			spin->setValue(value.toInt());
		} else if (QDateTimeEdit *time = qobject_cast<QDateTimeEdit *>(widget)) {
			// a time in ISO format, 2027-02-01T00:00:00Z
			time->setDateTime(QDateTime::fromString(value, Qt::ISODate));
		} else {
			out("ERROR no field " + arg);
		}
	} else if (cmd == "table") {
		// table NAME: TABLE NAME then the titles of the columns, the rows as shown, "[refused]" and "[sent]" after a
		// value typed in a cell, the selected row and the row the cell editor is in
		QTableView *table = named_table(arg);
		if (!table) return;
		QAbstractItemModel *model = table->model();
		auto print = [&arg](const QString &text) { out(QString("TABLE %1 %2").arg(arg, text)); };
		QStringList titles;
		for (int c = 0; c < model->columnCount(); c++) titles << model->headerData(c, Qt::Horizontal).toString().replace('\n', ", ");
		print("columns " + titles.join(" | "));
		for (int r = 0; r < model->rowCount(); r++) {
			QStringList cells;
			for (int c = 0; c < model->columnCount(); c++) {
				// EditStateRole of SchedulerTableModel
				int state = model->index(r, c).data(Qt::UserRole + 3).toInt();
				cells << model->index(r, c).data().toString() + (state == 2 ? "[refused]" : state == 1 ? "[sent]" : "");
			}
			print("row " + cells.join(" | "));
		}
		QModelIndexList selected = table->selectionModel()->selectedRows();
		print("selected " + (selected.isEmpty() ? QString("none") : selected.first().data().toString()));
		QLineEdit *edit = table->findChild<QLineEdit *>("SchedulerTableEditor");
		print("editor " + (edit && edit->isVisible() ? table->indexAt(edit->pos()).sibling(table->indexAt(edit->pos()).row(), 0).data().toString() : QString("none")));
		out("TABLE_END");
	} else if (cmd == "table_select" || cmd == "table_edit" || cmd == "table_type" || cmd == "table_tip") {
		// table_select NAME ROW: a click on the row with this text in its first column
		// table_edit NAME ROW COLUMN [VALUE]: a value typed in the cell, nothing clears it, and Enter; the column by the
		// first line of its title. table_type is the same without Enter. table_tip: TABLE_TIP and the tooltip of the cell
		QTableView *table = named_table(arg.section(' ', 0, 0));
		if (!table) return;
		QAbstractItemModel *model = table->model();
		int row = -1, column = cmd == "table_select" ? 0 : -1;
		for (int r = 0; r < model->rowCount(); r++) if (model->index(r, 0).data().toString() == arg.section(' ', 1, 1)) row = r;
		for (int c = 0; c < model->columnCount(); c++) {
			if (cmd != "table_select" && model->headerData(c, Qt::Horizontal).toString().section('\n', 0, 0) == arg.section(' ', 2, 2)) column = c;
		}
		QModelIndex index = model->index(row, column);
		if (!index.isValid()) {
			out("ERROR no cell " + arg);
			return;
		}
		if (cmd == "table_tip") {
			out("TABLE_TIP " + index.data(Qt::ToolTipRole).toString().replace('\n', ' '));
			return;
		}
		table->scrollTo(index);
		if (cmd == "table_select") {
			QPoint at = table->visualRect(index).center();
			for (QEvent::Type type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease }) {
				QMouseEvent event(type, at, table->viewport()->mapToGlobal(at), Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
				QApplication::sendEvent(table->viewport(), &event);
			}
			return;
		}
		// no click here: one on the selected cell makes Qt wait for a double click before it edits
		table->setCurrentIndex(index);
		if (!(index.flags() & Qt::ItemIsEditable)) {
			out("DISABLED " + arg);
			return;
		}
		table->edit(index);
		QLineEdit *edit = table->findChild<QLineEdit *>("SchedulerTableEditor");
		if (!edit) {
			out("ERROR no editor " + arg);
			return;
		}
		edit->selectAll();
		if (arg.section(' ', 3).isEmpty()) edit->del();
		else edit->insert(arg.section(' ', 3));
		if (cmd == "table_type") return;
		QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
		QApplication::sendEvent(edit, &enter);
	} else if (cmd == "table_sort") {
		// table_sort NAME COLUMN: a click on the title of a column
		QTableView *table = named_table(arg.section(' ', 0, 0));
		for (int c = 0; table && c < table->model()->columnCount(); c++) {
			if (table->model()->headerData(c, Qt::Horizontal).toString().section('\n', 0, 0) != arg.section(' ', 1)) continue;
			QHeaderView *header = table->horizontalHeader();
			QPoint at(header->sectionViewportPosition(c) + header->sectionSize(c) / 2, header->height() / 2);
			for (QEvent::Type type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease }) {
				QMouseEvent event(type, at, header->viewport()->mapToGlobal(at), Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
				QApplication::sendEvent(header->viewport(), &event);
			}
			return;
		}
		out("ERROR no column " + arg);
	} else if (cmd == "popup_items") {
		// popup_items: POPUP_ITEMS and the items of the open menu
		QMenu *menu = qobject_cast<QMenu *>(open_popup());
		QStringList items;
		for (QAction *action : menu ? menu->actions() : QList<QAction *>()) if (!action->isSeparator()) items << bare(action->text());
		out("POPUP_ITEMS " + items.join(" | "));
	} else if (cmd == "heap") {
		// heap: HEAP and the KB of the heap in use, after the deleted objects are gone and without the pictures Qt caches
		QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
		QPixmapCache::clear();
#if __GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33)
		struct mallinfo2 info = mallinfo2();
		out(QString("HEAP %1").arg((info.uordblks + info.hblkhd) / 1024));
#else
		struct mallinfo info = mallinfo();
		out(QString("HEAP %1").arg(((unsigned)info.uordblks + (unsigned)info.hblkhd) / 1024));
#endif
	} else if (cmd == "checkbox") {
		// checkbox on|off TEXT: a check box, clicked by the user when it is not in that state yet
		bool on = arg.section(' ', 0, 0) == "on";
		QString text = arg.section(' ', 1);
		QCheckBox *found = nullptr;
		for (QWidget *widget : QApplication::allWidgets()) {
			QCheckBox *box = qobject_cast<QCheckBox *>(widget);
			if (box && bare(box->text()) == text) found = box;
		}
		if (!found) out("ERROR no check box " + text);
		else if (found->isChecked() != on) found->click();
	} else if (cmd == "sync") {
		out("SYNC " + arg);
	}
}

static void poll() {
	QFile file(cmd_path);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return;
	file.seek(cmd_pos);
	QStringList lines;
	while (!file.atEnd()) lines << QString::fromUtf8(file.readLine()).trimmed();
	cmd_pos = file.pos();
	file.close();
	for (const QString &line : lines) {
		if (!line.isEmpty()) run(line);
	}
}

static void start() {
	cmd_path = qEnvironmentVariable("AIN_CMD");
	out_path = qEnvironmentVariable("AIN_OUT");
	if (cmd_path.isEmpty()) return;
	QTimer *timer = new QTimer();
	QObject::connect(timer, &QTimer::timeout, poll);
	timer->start(100);
}

Q_COREAPP_STARTUP_FUNCTION(start)
