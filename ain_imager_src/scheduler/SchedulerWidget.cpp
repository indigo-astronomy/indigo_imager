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

#include "SchedulerWidget.h"
#include "SchedulerTaskEditor.h"
#include "SchedulerTask.h"
#include "SchedulerTaskForm.h"
#include "SchedulerAltitudeChart.h"
#include "SchedulerAccounting.h"
#include "SchedulerFilterField.h"
#include "SchedulerLed.h"
#include "SchedulerProjectsPage.h"
#include "SexagesimalConverter.h"
#include "widget_state.h"

#include <algorithm>

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QMouseEvent>
#include <QMessageBox>
#include <QDateTime>
#include <QLocale>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTextStream>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QScrollBar>
#include <QSet>
#include <QPainter>
#include <QPainterPath>
#include <QStyledItemDelegate>
#include <QImage>
#include <QTimer>
#include <QtMath>
#include <cmath>
#include <cstring>
#include <functional>
#include <indigo/indigo_names.h>

#define SCHEDULER_AGENT_PREFIX     "Scheduler Agent"
#define SCRIPTING_AGENT_PREFIX     "Scripting Agent"
#define IMAGER_AGENT_PREFIX        "Imager Agent"
#define MOUNT_AGENT_PREFIX         "Mount Agent"

// the names of indigo_names.h: a property or an item the agent no longer has stops the build
#define P_ADD_TASK         AGENT_SCHEDULER_ADD_TASK_PROPERTY_NAME
#define P_DELETE_TASK      AGENT_SCHEDULER_DELETE_TASK_PROPERTY_NAME
#define P_URGENT_TASK      AGENT_SCHEDULER_URGENT_TASK_PROPERTY_NAME
#define P_TASKS            AGENT_SCHEDULER_TASKS_PROPERTY_NAME
#define P_RESET_TASK       AGENT_SCHEDULER_RESET_TASK_PROPERTY_NAME
#define P_TASK_COMMAND     AGENT_SCHEDULER_TASK_COMMAND_PROPERTY_NAME
#define P_START_PROCESS    AGENT_START_PROCESS_PROPERTY_NAME
#define P_ABORT_PROCESS    AGENT_ABORT_PROCESS_PROPERTY_NAME
#define P_PAUSE_PROCESS    AGENT_PAUSE_PROCESS_PROPERTY_NAME
#define P_STATE            AGENT_SCHEDULER_STATE_PROPERTY_NAME
#define P_CURRENT          AGENT_SCHEDULER_CURRENT_PROPERTY_NAME
#define P_TASK_PROGRESS    AGENT_SCHEDULER_TASK_PROGRESS_PROPERTY_NAME
#define P_SETTINGS         AGENT_SCHEDULER_SETTINGS_PROPERTY_NAME
#define P_DURATIONS        AGENT_SCHEDULER_OPERATION_DURATIONS_PROPERTY_NAME
#define P_HOOKS            AGENT_SCHEDULER_HOOKS_PROPERTY_NAME
#define P_NIGHT            AGENT_SCHEDULER_NIGHT_PROPERTY_NAME
#define P_STRATEGY         AGENT_SCHEDULER_STRATEGY_PROPERTY_NAME
#define P_DATA             AGENT_SCHEDULER_DATA_PROPERTY_NAME
#define P_DATA_DIR         AGENT_SCHEDULER_DATA_DIR_PROPERTY_NAME
#define P_HISTORY          AGENT_SCHEDULER_HISTORY_PROPERTY_NAME
#define P_CLEAR_HISTORY    AGENT_SCHEDULER_CLEAR_HISTORY_PROPERTY_NAME
#define P_PLAN             AGENT_SCHEDULER_PLAN_PROPERTY_NAME
// not in the INDIGO SDK of Ain yet
#ifndef AGENT_SCHEDULER_DATA_PROJECT_ITEM_NAME
#define AGENT_SCHEDULER_DATA_PROJECT_ITEM_NAME "PROJECT"
#endif
#define P_SAFETY_MISSING   AGENT_SCHEDULER_SAFETY_MISSING_PROPERTY_NAME

/* the restore defaults task acts as a hook that runs in front of every scheduled task: its setter steps start
   each task from the same equipment state; not in the INDIGO SDK of Ain yet */
#ifndef AGENT_SCHEDULER_HOOKS_DEFAULTS_ITEM_NAME
#define AGENT_SCHEDULER_HOOKS_DEFAULTS_ITEM_NAME "DEFAULTS"
#endif

static const char *hook_items[][2] = {
	{ AGENT_SCHEDULER_HOOKS_STARTUP_ITEM_NAME, "Startup" },
	{ AGENT_SCHEDULER_HOOKS_SHUTDOWN_ITEM_NAME, "Shutdown" },
	{ AGENT_SCHEDULER_HOOKS_NIGHT_START_ITEM_NAME, "Night start" },
	{ AGENT_SCHEDULER_HOOKS_NIGHT_END_ITEM_NAME, "Night end" },
	{ AGENT_SCHEDULER_HOOKS_IDLE_ITEM_NAME, "Idle" },
	{ AGENT_SCHEDULER_HOOKS_RESUME_ITEM_NAME, "Resume" },
	{ AGENT_SCHEDULER_HOOKS_UNSAFE_ITEM_NAME, "Unsafe" },
	{ AGENT_SCHEDULER_HOOKS_SAFE_ITEM_NAME, "Safe" },
	{ AGENT_SCHEDULER_HOOKS_DEFAULTS_ITEM_NAME, "Restore defaults" },
};

/* a hook the agent has, all of them before its hooks arrive; an older agent has fewer */
static bool hasHook(const SchedulerProperty& hooks, const char *name) {
	return hooks.items.isEmpty() || hooks.item(name) != nullptr;
}

/* AGENT_SCHEDULER_TASK_<id>, a stored task, not AGENT_SCHEDULER_TASK_COMMAND and the like */
static const QString& taskPrefix() {
	// "AGENT_SCHEDULER_TASK_" of "AGENT_SCHEDULER_TASK_%d"
	static const QString prefix = QString(AGENT_SCHEDULER_TASK_PROPERTY_NAME).section('%', 0, 0);
	return prefix;
}

static bool isTaskProperty(const QString& name) {
	if (!name.startsWith(taskPrefix())) return false;
	QString suffix = name.mid(taskPrefix().size());
	bool ok;
	suffix.toInt(&ok);
	return ok;
}

/* a page of the tabs as the pages of the other tabs of Ain: a styled panel with the default layout margins */
static QFrame *makePage(QBoxLayout **layout) {
	QFrame *page = new QFrame();
	page->setFrameShape(QFrame::StyledPanel);
	page->setContentsMargins(0, 0, 0, 0);
	*layout = new QVBoxLayout(page);
	return page;
}

/* The choices of a switch property as add_items_to_combobox() makes them for the other tabs:
   the labels of the items with their names as the data, the item that is on selected. The
   items are added again only when they change, an open popup stays as it is. */
static void setComboItems(QComboBox *combo, const SchedulerProperty& property) {
	bool same = combo->count() == property.items.size();
	for (int i = 0; same && i < combo->count(); i++) {
		same = combo->itemData(i).toString() == property.items[i].name && combo->itemText(i) == property.items[i].label;
	}
	combo->blockSignals(true);
	if (!same) {
		combo->clear();
		for (const SchedulerItem& item : property.items) {
			combo->addItem(item.label, item.name);
		}
	}
	for (int i = 0; i < property.items.size(); i++) {
		if (property.items[i].on) combo->setCurrentIndex(i);
	}
	combo->blockSignals(false);
	combo->setEnabled(!property.items.isEmpty());
}

/* The columns of the text tables of the agent, see SCHEDULER_DATA_MODEL.md: the task list, and the
   rows of the night plan, the timeline and the history. The lists have these columns in this order,
   they are found by name in the HEADER the agent sends, so columns it adds later are left out. PROJECT and
   CHARGE are there while the project time accounting is on, else they are empty. */
static const QStringList task_columns = { "ID", "NAME", "STATE", "FLAGS", "PRIORITY", "RUNS", "RETRIES", "DURATION", "NEXT", "LAST", "TARGET_TYPE", "PROJECT", "REASON" };
enum TaskColumn { T_ID, T_NAME, T_STATE, T_FLAGS, T_PRIORITY, T_RUNS, T_RETRIES, T_DURATION, T_NEXT, T_LAST, T_TARGET_TYPE, T_PROJECT, T_REASON };
static const QStringList row_columns = { "NIGHT", "START", "END", "ID", "NAME", "KIND", "PRIORITY", "STATE", "REPEAT", "QUALITY", "TARGET_TYPE", "TARGET", "PROJECT", "CHARGE", "REASON" };
enum RowColumn { R_NIGHT, R_START, R_END, R_ID, R_NAME, R_KIND, R_PRIORITY, R_STATE, R_REPEAT, R_QUALITY, R_TARGET_TYPE, R_TARGET, R_PROJECT, R_CHARGE, R_REASON };

/* the data of a row of a list besides its columns */
enum SchedulerRole {
	ROLE_KEY = Qt::UserRole,	// the ID of the row, "#12" for a task, "#12.3" for a run, "E17" for an event: the selection is kept by it
	ROLE_LIGHT = Qt::UserRole + 2,	// SchedulerState
	ROLE_TASK = Qt::UserRole + 3,	// the task ID of the row, "#12", empty for an event: the lists select the same task
	ROLE_NAME = Qt::UserRole + 4,	// the task name
	ROLE_HEADER = Qt::UserRole + 5,	// true for the header of a group of tasks, a caption and no task
	ROLE_FOLDED = Qt::UserRole + 6,	// true for the header of a folded group, its tasks are hidden
	ROLE_START = Qt::UserRole + 7,	// the start of the run a task card shows in its time column, 0 for none
	ROLE_END = Qt::UserRole + 8	// and its end, 0 when it is not known
};

/* the events, the rows of the history that are no run of a task, with their titles: the hold of unsafe conditions,
   the scheduler stopped, and those of the project time accounting */
static const QMap<QString, QString>& event_titles() {
	static const QMap<QString, QString> titles = {
		{ "hold", "Unsafe hold" }, { "stopped", "Stopped" },
		{ "semester", "Semester" }, { "allocation", "Hours" }, { "adjust", "Adjustment" }, { "balance", "Balance" } };
	return titles;
}

static bool is_event(const QStringList& row) {
	return event_titles().contains(row.value(R_KIND));
}

/* the title of a row of the night plan or the history: the task name, for an event that has no task its own */
static QString row_title(const QString& kind, const QString& name) {
	return event_titles().value(kind, name);
}

/* the time charged to the project of a row of the history, "charged 1h30"; the time an adjustment gives back is
   "refunded 0h45". Only a run that succeeded is charged. */
static QString charge_text(const QString& kind, const QString& state, const QString& project, const QString& charge) {
	if (charge.startsWith('-')) return "refunded " + charge.mid(1);
	if (!charge.isEmpty()) return "charged " + (charge.startsWith('+') ? charge.mid(1) : charge);
	// a running run is charged at its end
	bool run = (kind == "task" || kind == "urgent") && state != "RUNNING" && state != "ACTIVE";
	return run && !project.isEmpty() ? QString("not charged") : QString();
}

/* the TARGET_TYPE column as the task editor names it, a type of a later agent as it is */
static QString target_type_text(const QString& type) {
	if (type == "radec") return "coordinates";
	if (type == "orbit") return "orbital elements";
	return type;
}

/* "#12.3" is a run of the task "#12", "E17" an event of no task */
static QString task_of(const QString& id) {
	return id.startsWith('#') ? id.section('.', 0, 0) : QString();
}

/* "#42.2 Orion Nebula", the run in progress, as its ID and the name of its task */
static QPair<QString, QString> current_run(const QString& current) {
	static const QRegularExpression run(R"(^(#\d+\.\d+)\s+(.*)$)");
	QRegularExpressionMatch match = run.match(current);
	return match.hasMatch() ? qMakePair(match.captured(1), match.captured(2)) : qMakePair(QString(), current);
}

/* "07:32:24 +28:19:30", a J2000 position in the @target notation, RA in hours and declination in degrees */
static bool parse_target(const QString& text, double *ra, double *dec) {
	QStringList coordinates = text.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
	if (coordinates.size() != 2) return false;
	bool ok_ra, ok_dec;
	double r = SexagesimalConverter::stringToDouble(coordinates[0], &ok_ra);
	double d = SexagesimalConverter::stringToDouble(coordinates[1], &ok_dec);
	if (!ok_ra || !ok_dec) return false;
	*ra = r;
	*dec = d;
	return true;
}

static qint64 iso_time(const QString& text) {
	QDateTime time = QDateTime::fromString(text, Qt::ISODate);
	return time.isValid() ? time.toSecsSinceEpoch() : 0;
}

/* the date of the night of a time: a night runs from noon to noon at the site, longitude in degrees east */
static QDate night_of(qint64 time, double longitude) {
	return QDateTime::fromSecsSinceEpoch(time + qint64(longitude / 15 * 3600) - 12 * 3600, Qt::UTC).date();
}

/* a time of tonight needs no date */
static bool is_tonight(qint64 time, double longitude) {
	return night_of(time, longitude) == night_of(QDateTime::currentSecsSinceEpoch(), longitude);
}

/* "23:07", in UTC */
static QString clock_time(qint64 time) {
	return QDateTime::fromSecsSinceEpoch(time, Qt::UTC).toString("HH:mm");
}

/* "18 Dec 2026", the UTC date of a time that is not tonight */
static QString short_date(qint64 time) {
	return QLocale::c().toString(QDateTime::fromSecsSinceEpoch(time, Qt::UTC).date(), "d MMM yyyy");
}

/* "2h 01m", or "12m" under an hour */
static QString duration_text(qint64 seconds) {
	qint64 minutes = (seconds + 30) / 60;
	if (minutes < 60) return QString("%1m").arg(minutes);
	return QString("%1h %2m").arg(minutes / 60).arg(minutes % 60, 2, 10, QChar('0'));
}

/* a run is Ok when it succeeded, Busy while it runs, Alert for every other result; a planned
   run and an event are Idle */
static int row_light(const QStringList& row) {
	const QString& state = row[R_STATE];
	if (state == "SUCCEEDED") return SCHEDULER_OK;
	if (state == "RUNNING" || state == "ACTIVE") return SCHEDULER_BUSY;
	if (state == "PLANNED" || state == "ENDED" || state.isEmpty()) return SCHEDULER_IDLE;
	return SCHEDULER_ALERT;
}

/* a task is Busy while it runs, Ok when it is done, Alert when it failed, expired, was aborted, has a script
   error or can never run; the flags tell the last two for an agent that gives only QUEUED or WAITING */
static int task_light(const QStringList& row) {
	const QString& state = row[T_STATE];
	if (state == "RUNNING") return SCHEDULER_BUSY;
	if (state == "DONE") return SCHEDULER_OK;
	if (state == "FAILED" || state == "EXPIRED" || state == "ABORTED" || state == "ERROR" || state == "UNREACHABLE") return SCHEDULER_ALERT;
	if (row[T_FLAGS].contains("script error") || row[T_FLAGS].contains("unreachable")) return SCHEDULER_ALERT;
	return SCHEDULER_IDLE;
}

/* the flags of a task without the one its state already says, like "unplanned" of an UNPLANNED task */
static QString task_flags(const QString& state, const QString& flags) {
	static const QMap<QString, QString> said = { { "DISABLED", "disabled" }, { "ERROR", "script error" }, { "UNREACHABLE", "unreachable" }, { "HOOK", "hook" }, { "UNPLANNED", "unplanned" } };
	// why the accounting defers a task is in its reason
	static const QSet<QString> deferred = { "no project", "unknown project", "no semester", "no hours", "hours exhausted", "semester ends" };
	QStringList shown;
	for (const QString& flag : flags.split(',', Qt::SkipEmptyParts)) {
		if (state == "DEFERRED" && deferred.contains(flag.trimmed())) continue;
		if (flag.trimmed() != said.value(state)) shown.append(flag.trimmed());
	}
	return shown.join(", ");
}

/* The rows of a text table in the given columns: lines of columns joined by " | ", in the order
   of the header, the last one may contain " | " itself, "-" is an empty column */
static QList<QStringList> table_rows(const QString& header, const QStringList& lines, const QStringList& columns) {
	QStringList names;
	for (const QString& name : header.split('|')) names.append(name.trimmed());
	if (header.trimmed().isEmpty()) names = columns;
	QList<int> at;
	for (const QString& column : columns) at.append(names.indexOf(column));
	QList<QStringList> rows;
	for (const QString& line : lines) {
		QStringList values = scheduler_label_columns(line, names.size());
		QStringList row;
		for (int i : at) row.append(i >= 0 ? values.value(i) : QString());
		rows.append(row);
	}
	return rows;
}

/* The rows of the task list, the night plan and the history drawn as cards like the properties of
   the INDIGO Control Panel: a panel tinted by the state light, on the left a column with the light,
   the start and the end of the run on one line, its date below when it is not tonight, then
   the name in bold and the state on the right, the other columns below it with the coordinates of a
   run on the right, under the state, after the icon of the target type, and the reason on a line of its own.
   The columns stay in the model, hidden, so the lists keep their selection, their activation and
   their context menu. */
class SchedulerCardDelegate : public QStyledItemDelegate {
public:
	enum Kind { TaskCard, PlanCard, HistoryCard };

	SchedulerCardDelegate(Kind kind, QObject *parent) : QStyledItemDelegate(parent), m_kind(kind) {
	}

	QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
		QFontMetrics metrics(option.font);
		if (index.data(ROLE_HEADER).toBool()) {
			return QSize(200, HEADER_GAP + metrics.height() + 2 * MARGIN_Y);
		}
		// an event that ended has no details, its reason is the second line
		int lines = reason(index).isEmpty() || !hasDetails(index) ? 2 : 3;
		// below the bar as much room as on the right of the card
		int bar = hasRun(index) ? BAR_GAP + BAR_HEIGHT + PADDING_X - PADDING_Y : 0;
		int height = lines * metrics.height() + (lines - 1) * LINE_GAP + bar;
		return QSize(200, 2 * MARGIN_Y + 2 * PADDING_Y + height);
	}

	void paint(QPainter *painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
		if (index.data(ROLE_HEADER).toBool()) {
			paintHeader(painter, option, index);
			return;
		}
		painter->save();
		painter->setRenderHint(QPainter::Antialiasing, true);
		painter->setFont(option.font);
		// over the row background and the selection the view draws
		painter->fillRect(option.rect, option.palette.color(QPalette::Base));

		bool enabled = option.state & QStyle::State_Enabled;
		bool selected = option.state & QStyle::State_Selected;
		bool hover = option.state & QStyle::State_MouseOver;
		int light = index.data(ROLE_LIGHT).toInt();
		QColor background = cardColor(light);
		// a card under the mouse has a faint border
		QPen border = hover ? QPen(background.lighter(170), 1) : QPen(Qt::NoPen);

		QRectF card = QRectF(option.rect).adjusted(MARGIN_X + 0.5, MARGIN_Y + 0.5, -MARGIN_X - 0.5, -MARGIN_Y - 0.5);
		painter->setPen(border);
		painter->setBrush(background);
		painter->drawRoundedRect(card, 3, 3);
		if (selected) {
			// the selected card has a bar on the left, in the blue of its track in the chart, cut by the round corners
			QPainterPath shape, bar;
			shape.addRoundedRect(card, 3, 3);
			bar.addRect(QRectF(card.left(), card.top(), SELECTED_BAR, card.height()));
			bool dark = option.palette.color(QPalette::Base).lightness() < 128;
			painter->fillPath(shape.intersected(bar), SchedulerSky::markedColor(dark));
		}

		QFontMetrics metrics(option.font);
		QColor text = option.palette.color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::Text);
		QColor dim = text;
		dim.setAlpha(150);
		QRect content = card.toRect().adjusted(PADDING_X, PADDING_Y, -PADDING_X, -PADDING_Y);
		int line = metrics.height() + LINE_GAP;
		QFont bold = option.font;
		bold.setBold(true);
		QFontMetrics bold_metrics(bold);

		// the time column: the light, the start in the text color, the dash and the end in grey, "10:53 – 10:54",
		// the date of a run that is not tonight below them in grey, a dash for no time
		QIcon icon = qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
		int led_size = 10;
		icon.paint(painter, QRect(content.left(), content.top() + metrics.height() / 2 - led_size / 2 + 1, led_size, led_size));
		content.setLeft(content.left() + led_size + 6);
		QPair<qint64, qint64> when = times(index);
		int time_width = timeWidth(option.font);
		QRect time_rect(content.left(), content.top(), time_width, metrics.height());
		if (when.first > 0) {
			painter->setPen(text);
			QString start = clock_time(when.first);
			painter->drawText(time_rect, Qt::AlignLeft | Qt::AlignVCenter, start);
			if (when.second > when.first) {
				painter->setPen(dim);
				painter->drawText(time_rect.adjusted(metrics.horizontalAdvance(start), 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8(" \u2013 ") + clock_time(when.second));
			}
			painter->setPen(dim);
			if (needsDate(index)) {
				painter->drawText(time_rect.translated(0, line), Qt::AlignLeft | Qt::AlignVCenter, short_date(when.first));
			}
		} else {
			painter->setPen(dim);
			painter->drawText(time_rect, Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8("\u2013"));
		}
		QColor rule = text;
		rule.setAlpha(50);
		painter->setPen(QPen(rule, 1));
		int rule_x = content.left() + time_width + TIME_GAP / 2;
		painter->drawLine(QPointF(rule_x + 0.5, content.top() + 1), QPointF(rule_x + 0.5, content.bottom()));
		content.setLeft(content.left() + time_width + TIME_GAP);

		// first line: the name and its ID, on the right the state
		QRect first(content.left(), content.top(), content.width(), metrics.height());
		// the state of the task or of the run on the right; an event that ended has none
		QString right = column(index, m_kind == TaskCard ? int(T_STATE) : int(R_STATE));
		if (right == "ENDED") right.clear();
		int right_width = right.isEmpty() ? 0 : qMin(metrics.horizontalAdvance(right) + 2, first.width() / 2);
		painter->setPen(enabled ? stateTextColor(light, text) : text);
		painter->drawText(first, Qt::AlignRight | Qt::AlignVCenter, metrics.elidedText(right, Qt::ElideRight, right_width));
		painter->setFont(bold);
		painter->setPen(text);
		QRect name_rect = first.adjusted(0, 0, -(right_width + (right_width ? 12 : 0)), 0);
		QString name = bold_metrics.elidedText(title(index), Qt::ElideRight, name_rect.width());
		painter->drawText(name_rect, Qt::AlignLeft | Qt::AlignVCenter, name);
		painter->setFont(option.font);
		QString id = column(index, m_kind == TaskCard ? int(T_ID) : int(R_ID));
		int id_left = name_rect.left() + bold_metrics.horizontalAdvance(name) + 6;
		if (!id.isEmpty() && id_left < name_rect.right()) {
			painter->setPen(dim);
			painter->drawText(QRect(id_left, name_rect.top(), name_rect.right() - id_left, name_rect.height()), Qt::AlignLeft | Qt::AlignVCenter, metrics.elidedText(id, Qt::ElideRight, name_rect.right() - id_left));
		}

		// second line: the other columns, a label only where the value does not say what it is, on the right
		// the coordinates of the run under its state; the details are cut first, the coordinates are shown
		// whole or not at all
		QRect second(content.left(), content.top() + line, content.width(), metrics.height());
		QString where = target(index);
		if (!where.isEmpty()) {
			int where_width = metrics.horizontalAdvance(where) + 2;
			if (where_width + 12 + metrics.horizontalAdvance("Priority") <= second.width()) {
				painter->setPen(text);
				painter->drawText(second, Qt::AlignRight | Qt::AlignVCenter, where);
				second.setRight(second.right() - where_width - 12);
			} else {
				where.clear();
			}
		}
		// the icon of the target type before the coordinates, a task card has it alone in their place
		QString type = column(index, m_kind == TaskCard ? int(T_TARGET_TYPE) : int(R_TARGET_TYPE));
		if (type == "radec" || type == "orbit") {
			QColor icon_color = text;
			icon_color.setAlpha(190);
			int icon_right = second.right() + (where.isEmpty() ? 0 : 12 - TYPE_GAP);
			paintTargetType(painter, QPointF(icon_right - TYPE_SIZE / 2.0, second.top() + metrics.height() / 2.0 + 0.5), type, icon_color);
			second.setRight(icon_right - TYPE_SIZE - 12);
		}
		int x = second.left();
		bool first_part = true;
		for (const auto& part : details(index)) {
			if (part.second.isEmpty()) continue;
			QString separator = first_part ? QString() : QString("  ·  ");
			QString label = part.first.isEmpty() ? QString() : part.first + " ";
			int width = second.right() - x;
			if (width <= 0) break;
			painter->setPen(dim);
			QString head = metrics.elidedText(separator + label, Qt::ElideRight, width);
			painter->drawText(QRect(x, second.top(), width, second.height()), Qt::AlignLeft | Qt::AlignVCenter, head);
			x += metrics.horizontalAdvance(head);
			width = second.right() - x;
			if (width <= 0) break;
			painter->setPen(text);
			QString value = metrics.elidedText(part.second, Qt::ElideRight, width);
			painter->drawText(QRect(x, second.top(), width, second.height()), Qt::AlignLeft | Qt::AlignVCenter, value);
			x += metrics.horizontalAdvance(value);
			first_part = false;
		}

		// third line: the reason, the tooltip has all of it
		QString why = reason(index);
		if (!why.isEmpty()) {
			QRect third(content.left(), content.top() + (hasDetails(index) ? 2 : 1) * line, content.width(), metrics.height());
			QFont italic = option.font;
			italic.setItalic(true);
			painter->setFont(italic);
			painter->setPen(dim);
			painter->drawText(third, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(italic).elidedText(why, Qt::ElideRight, third.width()));
		}

		if (hasRun(index)) {
			// right under the details, also when the date in the time column makes the card higher
			QRect bar(content.left(), content.top() + 2 * metrics.height() + LINE_GAP + BAR_GAP, content.width(), BAR_HEIGHT);
			paintNight(painter, option, index, bar, text, light);
		}
		painter->restore();
	}

private:
	/* The target type of a task or a run: a galaxy with a star for coordinates, a body on its orbit for
	   orbital elements. It is grey, the colors of a card tell the state. */
	static void paintTargetType(QPainter *painter, const QPointF& center, const QString& type, const QColor& color) {
		painter->save();
		painter->setRenderHint(QPainter::Antialiasing, true);
		painter->translate(center);
		painter->setPen(QPen(color, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		painter->setBrush(Qt::NoBrush);
		if (type == "radec") {
			// two arms from the core of the galaxy, seen almost face-on
			const double radius = 5.6, core = 1.6, flat = 0.95, turn = 3.9;
			QPainterPath arms;
			for (double side : { 0.0, M_PI }) {
				for (int i = 0; i <= 40; i++) {
					double angle = side + turn * i / 40, r = core * 0.8 + (radius - core * 0.8) * i / 40;
					QPointF point(r * std::cos(angle), flat * r * std::sin(angle));
					if (i == 0) arms.moveTo(point);
					else arms.lineTo(point);
				}
			}
			painter->save();
			painter->translate(-0.8, 1.2);
			painter->rotate(28);
			painter->drawPath(arms);
			painter->setPen(Qt::NoPen);
			painter->setBrush(color);
			painter->drawEllipse(QPointF(0, 0), core, core * flat);
			painter->restore();
			// the small star on its upper right, four points joined by arcs
			const double tip = 2.7, curve = tip * 0.12;
			QPainterPath star;
			star.moveTo(0, -tip);
			star.quadTo(curve, -curve, tip, 0);
			star.quadTo(curve, curve, 0, tip);
			star.quadTo(-curve, curve, -tip, 0);
			star.quadTo(-curve, -curve, 0, -tip);
			painter->translate(4.4, -4.4);
			painter->setPen(QPen(color, 0.5));
			painter->setBrush(color);
			painter->drawPath(star);
		} else {
			// the body is on the upper right of the orbit, the line is open around it
			const double a = 5.9, b = 4.4, body = qDegreesToRadians(45.0), gap = 3.2;
			const QPointF at(a * std::cos(body), -b * std::sin(body));
			QPainterPath orbit;
			bool open = true;
			for (int i = 0; i <= 120; i++) {
				double angle = body + 2 * M_PI * i / 120;
				QPointF point(a * std::cos(angle), -b * std::sin(angle));
				bool hidden = std::hypot(point.x() - at.x(), point.y() - at.y()) < gap;
				if (!hidden && open) orbit.moveTo(point);
				else if (!hidden) orbit.lineTo(point);
				open = hidden;
			}
			painter->rotate(-25);
			painter->setPen(QPen(color, 1.2, Qt::SolidLine, Qt::FlatCap));
			painter->drawPath(orbit);
			painter->setPen(Qt::NoPen);
			painter->setBrush(color);
			painter->drawEllipse(at, 2, 2);
		}
		painter->restore();
	}

	/* The night of the chart under a run of the night plan: the shading of the twilight, the interval
	   of the run in the color of its state and the present time */
	void paintNight(QPainter *painter, const QStyleOptionViewItem& option, const QModelIndex& index, const QRect& bar, const QColor& text, int light) const {
		QWidget *view = qobject_cast<QWidget *>(parent());
		if (!view || !view->property("siteKnown").toBool() || bar.width() < 10) {
			return;
		}
		double latitude = view->property("latitude").toDouble();
		double longitude = view->property("longitude").toDouble();
		qint64 now = QDateTime::currentSecsSinceEpoch();
		// the window and the shading change slowly, they are computed again once a minute or for a new size
		QColor base = option.palette.color(QPalette::Base);
		bool dark = base.lightness() < 128;
		QString key = QString("%1 %2 %3 %4 %5").arg(now / 60).arg(latitude).arg(longitude).arg(bar.width()).arg(base.rgba());
		if (key != m_night_key) {
			m_night_key = key;
			m_night = SchedulerSky::nightWindow(now, latitude, longitude);
			double span = double(m_night.second - m_night.first);
			m_night_strip = QImage(bar.width(), 1, QImage::Format_ARGB32_Premultiplied);
			m_night_strip.fill(base);
			QPainter strip(&m_night_strip);
			// the twilight in the blue of the web UI, as in the chart
			for (int x = 0; x < bar.width(); x += 2) {
				QColor sky = SchedulerSky::twilightShade(SchedulerSky::sunAltitude(m_night.first + qint64((x + 1) / double(bar.width()) * span), latitude, longitude), dark);
				if (sky.alpha()) {
					strip.fillRect(QRect(x, 0, 2, 1), sky);
				}
			}
		}
		double span = double(m_night.second - m_night.first);
		auto x_of = [&](qint64 t) { return bar.left() + qBound(0.0, (t - m_night.first) / span, 1.0) * bar.width(); };
		// a frame with round corners, the night and the run inside it
		QPainterPath frame_path;
		frame_path.addRoundedRect(QRectF(bar).adjusted(0.5, 0.5, -0.5, -0.5), 2, 2);
		painter->save();
		painter->setClipPath(frame_path);
		painter->setRenderHint(QPainter::Antialiasing, false);
		painter->drawImage(bar, m_night_strip);

		QPair<qint64, qint64> times = runTimes(index);
		double x1 = x_of(times.first), x2 = x_of(qMax(times.second, times.first + 60));
		QColor run = text;
		run.setAlpha(200);
		painter->fillRect(QRectF(x1, bar.top() + 1, qMax(2.0, x2 - x1), bar.height() - 2), stateTextColor(light, run));
		if (now >= m_night.first && now <= m_night.second) {
			// the present time as in the altitude chart, inside the frame like the run
			double x = qBound(bar.left() + 1.0, x_of(now), bar.left() + bar.width() - 2.0);
			// a pixel on both sides is a bit darker, for contrast on a run and in the twilight
			painter->fillRect(QRectF(x - 1, bar.top() + 1, 3, bar.height() - 2), QColor(0, 0, 0, 26));
			painter->fillRect(QRectF(x, bar.top() + 1, 1, bar.height() - 2), NOW_LINE);
		}
		painter->restore();
		QColor frame = text;
		frame.setAlpha(70);
		painter->setRenderHint(QPainter::Antialiasing, true);
		painter->setPen(frame);
		painter->setBrush(Qt::NoBrush);
		painter->drawPath(frame_path);
	}

	static const int BAR_HEIGHT = 8;
	static const int BAR_GAP = 4;
	mutable QString m_night_key;
	mutable QPair<qint64, qint64> m_night;
	mutable QImage m_night_strip;

	static const int MARGIN_X = 4;
	static const int MARGIN_Y = 3;
	static const int PADDING_X = 6;
	static const int SELECTED_BAR = 3;
	static const int PADDING_Y = 4;
	static const int LINE_GAP = 1;
	static const int HEADER_GAP = 10;
	static const int TIME_GAP = 13;
	static const int TYPE_SIZE = 14;
	static const int TYPE_GAP = 4;

	/* the width of the time column, the same in every card so the times line up */
	static int timeWidth(const QFont& font) {
		QFontMetrics metrics(font);
		return qMax(metrics.horizontalAdvance(QString::fromUtf8("00:00 \u2013 00:00")), metrics.horizontalAdvance("30 Dec 2026")) + 2;
	}

	/* the run of a card: of a task the one the task list found for it, else its start and end */
	QPair<qint64, qint64> times(const QModelIndex& index) const {
		if (m_kind == TaskCard) return qMakePair(index.data(ROLE_START).toLongLong(), index.data(ROLE_END).toLongLong());
		return runTimes(index);
	}

	/* a run that is not tonight has its date in the time column */
	bool needsDate(const QModelIndex& index) const {
		qint64 start = times(index).first;
		QWidget *view = qobject_cast<QWidget *>(parent());
		return start > 0 && !is_tonight(start, view ? view->property("longitude").toDouble() : 0);
	}

	/* the header of a group: a chevron, down when the group is open and right when it is folded, its
	   name and count in bold capitals, a rule up to the right edge */
	static void paintHeader(QPainter *painter, const QStyleOptionViewItem& option, const QModelIndex& index) {
		painter->save();
		painter->fillRect(option.rect, option.palette.color(QPalette::Base));
		QFont font = option.font;
		font.setBold(true);
		font.setCapitalization(QFont::AllUppercase);
		painter->setFont(font);
		QRect text = option.rect.adjusted(MARGIN_X + PADDING_X, HEADER_GAP, -MARGIN_X, -MARGIN_Y);
		QString caption = index.data(Qt::DisplayRole).toString();
		// a header has no flags, so the view gives it the disabled colours: the text of the cards instead,
		// greyed as the details of the cards, so the header does not stand out over the task names
		QColor color = option.palette.color(QPalette::Active, QPalette::Text);
		color.setAlpha(150);
		qreal size = QFontMetrics(font).height() * 0.4;
		QPointF center(text.left() + size / 2, text.center().y() + 0.5);
		QPolygonF chevron;
		if (index.data(ROLE_FOLDED).toBool()) {
			chevron << center + QPointF(-size / 3, -size / 2) << center + QPointF(size * 2 / 3, 0) << center + QPointF(-size / 3, size / 2);
		} else {
			chevron << center + QPointF(-size / 2, -size / 3) << center + QPointF(size / 2, -size / 3) << center + QPointF(0, size * 2 / 3);
		}
		// only the chevron is antialiased, the rule stays a sharp line of one pixel
		painter->setRenderHint(QPainter::Antialiasing, true);
		painter->setPen(Qt::NoPen);
		painter->setBrush(color);
		painter->drawPolygon(chevron);
		painter->setRenderHint(QPainter::Antialiasing, false);
		text.setLeft(text.left() + qRound(size) + 6);
		painter->setPen(color);
		painter->drawText(text, Qt::AlignLeft | Qt::AlignVCenter, caption);
		int rule_left = text.left() + QFontMetrics(font).horizontalAdvance(caption) + 10;
		QColor rule = option.palette.color(QPalette::Active, QPalette::Text);
		rule.setAlpha(80);
		painter->setPen(QPen(rule, 1));
		int y = text.center().y() + 1;
		if (rule_left < text.right()) painter->drawLine(rule_left, y, text.right(), y);
		painter->restore();
	}

	/* the colors of the cards are the state backgrounds of the widgets of Ain; an idle and a running card a touch
	   brighter, so they stand out of the list */
	static QColor cardColor(int light) {
		switch (light) {
			case SCHEDULER_OK: return STATE_OK_BACKGROUND;
			case SCHEDULER_BUSY: return STATE_BUSY_BACKGROUND.lighter(115);
			case SCHEDULER_ALERT: return STATE_ALERT_BACKGROUND;
			default: return STATE_IDLE_BACKGROUND.lighter(125);
		}
	}

	static QColor stateTextColor(int light, const QColor& text) {
		switch (light) {
			case SCHEDULER_OK: return STATE_OK_TEXT;
			case SCHEDULER_BUSY: return STATE_BUSY_TEXT;
			case SCHEDULER_ALERT: return STATE_ALERT_TEXT;
			default: return text;
		}
	}

	static QString column(const QModelIndex& index, int column) {
		return index.sibling(index.row(), column).data(Qt::DisplayRole).toString();
	}

	QString title(const QModelIndex& index) const {
		if (m_kind == TaskCard) return column(index, T_NAME);
		return row_title(column(index, R_KIND), column(index, R_NAME));
	}

	QList<QPair<QString, QString>> details(const QModelIndex& index) const {
		switch (m_kind) {
			case TaskCard: {
				// "1h30 estimate" says what it is; the flags, like "disabled" or "unplanned", last; the next start is in the time column
				return { { "Priority", column(index, T_PRIORITY) }, { "runs", column(index, T_RUNS) }, { "retries left", column(index, T_RETRIES) },
					{ "", column(index, T_DURATION) }, { "project", column(index, T_PROJECT) }, { "", task_flags(column(index, T_STATE), column(index, T_FLAGS)) } };
			}
			case PlanCard:
				// a run has the night bar in place of the reason line, its reason, like a meridian flip, is a detail;
				// its state is on the right
				return { { "Priority", column(index, R_PRIORITY) }, { "run", column(index, R_REPEAT) }, { "quality", column(index, R_QUALITY) },
					{ "", column(index, R_REASON) } };
			default:
				// the priority, like "normal 50", "urgent" or "hook night end", the repeats done when it ran; the result is on
				// the right; an event that ended has only its time and its reason
				return { { "Priority", column(index, R_PRIORITY) }, { "run", column(index, R_REPEAT) }, { "quality", column(index, R_QUALITY) },
					{ "project", column(index, R_PROJECT) }, { "", charge_text(column(index, R_KIND), column(index, R_STATE), column(index, R_PROJECT), column(index, R_CHARGE)) } };
		}
	}

	/* the position of a run of the plan or the history, "03:12:44 +41:16:09", as the agent gives it */
	QString target(const QModelIndex& index) const {
		return m_kind == TaskCard ? QString() : column(index, R_TARGET).simplified();
	}

	bool hasDetails(const QModelIndex& index) const {
		if (!target(index).isEmpty()) return true;
		for (const auto& part : details(index)) {
			if (!part.second.isEmpty()) return true;
		}
		return false;
	}

	/* a planned or a running run of the night plan, the plan lists only those */
	bool hasRun(const QModelIndex& index) const {
		return m_kind == PlanCard && runTimes(index).first > 0;
	}

	static QPair<qint64, qint64> runTimes(const QModelIndex& index) {
		return qMakePair(iso_time(column(index, R_START)), iso_time(column(index, R_END)));
	}

	QString reason(const QModelIndex& index) const {
		switch (m_kind) {
			case TaskCard: return column(index, T_REASON);
			case HistoryCard: return column(index, R_REASON);
			default: return QString();
		}
	}

	Kind m_kind;
};

/* Escape, a click on the empty space under the cards or a Ctrl+click on the selected card clears the
   selection of a list, and with it the selection of the other list and the highlight in the chart */
/* folds or unfolds the group of a header: hides or shows its tasks, up to the next header, and keeps the
   folded groups on the list, so they stay folded when the list is rebuilt. A selected task folded away is
   no longer selected. */
static void toggleGroup(QTreeWidget *list, QTreeWidgetItem *header) {
	// a filtered list shows what it finds in every group, the folded groups come back with the filter cleared
	if (list->property("filtered").toBool()) return;
	bool fold = !header->data(0, ROLE_FOLDED).toBool();
	header->setData(0, ROLE_FOLDED, fold);
	QString key = header->data(0, ROLE_KEY).toString();
	QStringList folded = list->property("foldedGroups").toStringList();
	folded.removeAll(key);
	if (fold) folded.append(key);
	list->setProperty("foldedGroups", folded);
	for (int i = list->indexOfTopLevelItem(header) + 1; i < list->topLevelItemCount(); i++) {
		QTreeWidgetItem *item = list->topLevelItem(i);
		if (item->data(0, ROLE_HEADER).toBool()) break;
		if (fold && item == list->currentItem()) {
			list->setCurrentItem(nullptr);
			list->clearSelection();
		}
		item->setHidden(fold);
	}
}

class SchedulerDeselectFilter : public QObject {
public:
	explicit SchedulerDeselectFilter(QTreeWidget *list) : QObject(list), m_list(list) {
	}

	bool eventFilter(QObject *watched, QEvent *event) override {
		if (event->type() == QEvent::KeyPress && watched == m_list && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape && m_list->currentItem()) {
			deselect();
			return true;
		}
		// a click on the header of a group folds or unfolds it; the second click of a double click too
		if ((event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonDblClick) && watched == m_list->viewport()) {
			QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
			QTreeWidgetItem *item = m_list->itemAt(mouse->pos());
			if (item != nullptr && item->data(0, ROLE_HEADER).toBool()) {
				if (mouse->button() == Qt::LeftButton) toggleGroup(m_list, item);
				return true;
			}
		}
		if (event->type() == QEvent::MouseButtonPress && watched == m_list->viewport()) {
			QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
			QTreeWidgetItem *item = m_list->itemAt(mouse->pos());
			bool empty = item == nullptr;
			bool toggle = item != nullptr && item == m_list->currentItem() && (mouse->modifiers() & Qt::ControlModifier);
			if (mouse->button() == Qt::LeftButton && (empty || toggle)) {
				if (m_list->currentItem()) deselect();
				return true;
			}
		}
		return false;
	}

private:
	QTreeWidget *m_list;

	void deselect() {
		m_list->setCurrentItem(nullptr);
		m_list->clearSelection();
	}
};

static QTreeWidget *makeList(const QStringList& columns, SchedulerCardDelegate::Kind kind) {
	QTreeWidget *list = new QTreeWidget();
	// the style takes the frame of a list in a tab away, Ain draws it as for the object list
	list->setStyleSheet("QTreeWidget {border: 1px solid #404040;}");
	list->setColumnCount(columns.size());
	list->setHeaderLabels(columns);
	// one card per row in the first column, the others are only data for the card and the tooltip
	list->setHeaderHidden(true);
	for (int i = 1; i < columns.size(); i++) {
		list->setColumnHidden(i, true);
	}
	list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	list->setItemDelegate(new SchedulerCardDelegate(kind, list));
	list->setRootIsDecorated(false);
	list->setIndentation(0);
	list->setUniformRowHeights(false);
	list->setAlternatingRowColors(false);
	list->setMouseTracking(true);
	list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	list->setSelectionMode(QAbstractItemView::SingleSelection);
	// the agent redefines a list when a label changes, the selection the user made is kept by name
	QObject::connect(list, &QTreeWidget::currentItemChanged, list, [list](QTreeWidgetItem *current) {
		if (!list->property("rebuilding").toBool()) {
			list->setProperty("selectedName", current ? current->data(0, Qt::UserRole) : QVariant());
		}
	});
	SchedulerDeselectFilter *deselect = new SchedulerDeselectFilter(list);
	list->installEventFilter(deselect);
	list->viewport()->installEventFilter(deselect);
	return list;
}

/* rebuilds a list from the rows of a text table, in the columns of the list, keeping the selected
   and the visible row; the rows of a task have its ID and name in these columns */
static void fillList(QTreeWidget *list, const QList<QStringList>& rows, int idColumn, int nameColumn, int (*light)(const QStringList&), QString (*group)(const QStringList&) = nullptr) {
	QString selected = list->property("selectedName").toString();
	int scroll = list->verticalScrollBar() ? list->verticalScrollBar()->value() : 0;
	list->setProperty("rebuilding", true);
	list->clear();
	QTreeWidgetItem *current = nullptr;
	// the rows of a group follow each other, its header comes first with the count of its rows
	QTreeWidgetItem *header = nullptr;
	int in_group = 0;
	const QStringList folded = list->property("filtered").toBool() ? QStringList() : list->property("foldedGroups").toStringList();
	auto end_group = [&]() {
		if (header) header->setText(0, QString("%1 (%2)").arg(header->text(0)).arg(in_group));
	};
	for (const QStringList& columns : rows) {
		if (group && (!header || header->data(0, ROLE_KEY).toString() != group(columns))) {
			end_group();
			header = new QTreeWidgetItem(QStringList(group(columns)));
			header->setData(0, ROLE_HEADER, true);
			header->setData(0, ROLE_KEY, group(columns));
			header->setData(0, ROLE_FOLDED, folded.contains(group(columns)));
			// a caption: no selection, no activation, no context menu, the keys pass over it
			header->setFlags(Qt::NoItemFlags);
			list->addTopLevelItem(header);
			in_group = 0;
		}
		in_group++;
		QTreeWidgetItem *row = new QTreeWidgetItem(columns);
		QString id = columns.value(idColumn);
		int state = light(columns);
		row->setData(0, ROLE_KEY, id);
		row->setData(0, ROLE_TASK, task_of(id));
		row->setData(0, ROLE_NAME, columns.value(nameColumn));
		row->setData(0, ROLE_LIGHT, state);
		row->setIcon(0, scheduler_led(state));
		// the card cuts long texts, the tooltip has every column with its title
		QStringList tooltip;
		for (int c = 0; c < row->columnCount(); c++) {
			if (!row->text(c).isEmpty()) {
				QString title = list->headerItem()->text(c);
				QString value = title == "Target type" ? target_type_text(row->text(c)) : row->text(c);
				tooltip << QString("<b>%1:</b> %2").arg(title.toHtmlEscaped(), value.toHtmlEscaped());
			}
		}
		row->setToolTip(0, tooltip.join("<br>"));
		list->addTopLevelItem(row);
		// a task of a folded group is hidden, and it is not selected
		row->setHidden(header && header->data(0, ROLE_FOLDED).toBool());
		if (!selected.isEmpty() && id == selected && current == nullptr && !row->isHidden()) {
			current = row;
		}
	}
	end_group();
	if (current) {
		list->setCurrentItem(current);
	}
	if (list->verticalScrollBar()) {
		list->verticalScrollBar()->setValue(scroll);
	}
	list->setProperty("rebuilding", false);
}

/* "Next run" for "NEXT_RUN", the titles of the tooltips */
static QStringList column_titles(const QStringList& columns) {
	QStringList titles;
	for (const QString& column : columns) {
		QString title = column == "ID" ? column : column.toLower().replace('_', ' ');
		titles.append(title.left(1).toUpper() + title.mid(1));
	}
	return titles;
}

SchedulerWidget::SchedulerWidget(QWidget *parent) : QWidget(parent) {
	setObjectName("SchedulerView");
	m_accounting = new SchedulerAccounting(this);
	connect(m_accounting, &SchedulerAccounting::sendRequests, this, &SchedulerWidget::send);
	connect(m_accounting, &SchedulerAccounting::changed, this, &SchedulerWidget::onAccountingChanged);
	buildControlPanel();

	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);

	/* the editor is opened from a task, so it is not a tab of its own: it takes the place of
	   the task list, the header form and the steps need the room, and its back button returns
	   to the list or the tab it was opened from */
	m_editor = new SchedulerTaskEditor();
	m_editor->setAccounting(m_accounting);
	// the arrow of the previous image button of the image viewer and the tab it returns to;
	// a push button as Submit beside it, a tool button does not center an icon with a text
	m_editor_back = new QPushButton();
	m_editor_back->setObjectName("SchedulerEditorBack");
	m_editor_back->setIcon(QIcon(":resource/previous.png"));
	// as wide as the arrow and the text, not the minimum width of the push buttons; the
	// text starts with a space, a push button has no spacing between its icon and text
	m_editor_back->setStyleSheet("min-width: 0px; padding: 3px 2px;");
	connect(m_editor_back, &QToolButton::clicked, this, &SchedulerWidget::showTaskList);
	m_editor->addLeadingWidget(m_editor_back);
	m_tasks_stack = new QStackedWidget();
	m_tasks_stack->setObjectName("SchedulerTasksStack");
	// the style pads and frames a stacked widget: without it the task list has the margins of the night plan and the history
	m_tasks_stack->setStyleSheet("#SchedulerTasksStack { padding: 0px; border: none; }");
	m_tasks_list = buildTasksPage();
	m_tasks_stack->addWidget(m_tasks_list);
	m_tasks_stack->addWidget(m_editor);
	m_tabs = new QTabWidget();
	m_tabs->setObjectName("SchedulerTabs");
	m_tabs->addTab(m_tasks_stack, "Tasks");
	m_plan_page = buildPlanPage();
	m_tabs->addTab(m_plan_page, "Night plan");
	m_history_page = buildHistoryPage();
	m_tabs->addTab(m_history_page, "History");
	// its tab is shown for an agent with the accounting
	m_projects_page = new SchedulerProjectsPage(m_accounting, this);
	m_projects_page->hide();
	connect(m_projects_page, &SchedulerProjectsPage::showTasks, this, &SchedulerWidget::showProjectTasks);
	connect(m_projects_page, &SchedulerProjectsPage::showHistory, this, &SchedulerWidget::showProjectHistory);
	m_tabs->addTab(buildHooksPage(), "Hooks");
	m_tabs->addTab(buildSettingsPage(), "Settings");
	layout->addWidget(m_tabs);
	// the bar of the changes in the editor goes with the list that is shown
	connect(m_tabs, &QTabWidget::currentChanged, this, &SchedulerWidget::updateUnsavedBar);
	// a click on the Tasks tab that is shown returns from the editor to the list
	connect(m_tabs, &QTabWidget::tabBarClicked, this, [this](int index) {
		if (index == m_tabs->currentIndex() && m_tabs->widget(index) == m_tasks_stack && m_tasks_stack->currentWidget() == m_editor) {
			// the list of this tab, the back button is the way to the tab the editor was opened from
			m_editor_origin = nullptr;
			showTaskList();
		}
	});

	connect(m_editor, &SchedulerTaskEditor::applyTask, this, [this](const QString& name, const QString& text) {
		// the stored task the editor shows, else the one with the name of the task, else a new one
		QString property = name.isEmpty() ? QString() : taskProperty(name);
		if (property.isEmpty()) {
			QString task_name = SchedulerTask::fromText(text).name().trimmed();
			if (!task_name.isEmpty()) property = taskProperty(task_name);
		}
		sendTask(property.isEmpty() ? QString(P_ADD_TASK) : property, text);
	});
	connect(m_editor, &SchedulerTaskEditor::submitUrgent, this, [this](const QString& text) {
		sendTask(P_URGENT_TASK, text);
	});
	connect(m_editor, &SchedulerTaskEditor::logMessage, this, [this](const QString& message, bool alert) {
		emit logMessage("Task editor: " + message, alert);
	});

	clearAgent();
}

bool SchedulerWidget::isSchedulerDevice(const QString& device) {
	return device.startsWith(SCHEDULER_AGENT_PREFIX);
}

QString SchedulerWidget::selectedAgent() const {
	return m_agent_select->currentData().toString();
}

QString SchedulerWidget::scriptingAgent() const {
	QString agent = selectedAgent();
	if (agent.isEmpty()) {
		return QString();
	}
	// the scheduler uses the Scripting Agent of its own server, see SCHEDULER.md
	return SCRIPTING_AGENT_PREFIX + agent.mid(strlen(SCHEDULER_AGENT_PREFIX));
}

QString SchedulerWidget::imagerAgent() const {
	QString agent = selectedAgent();
	if (agent.isEmpty()) {
		return QString();
	}
	// the sequences of the tasks use the Imager Agent of the server by default
	return IMAGER_AGENT_PREFIX + agent.mid(strlen(SCHEDULER_AGENT_PREFIX));
}

QString SchedulerWidget::mountAgent() const {
	QString agent = selectedAgent();
	if (agent.isEmpty()) {
		return QString();
	}
	return MOUNT_AGENT_PREFIX + agent.mid(strlen(SCHEDULER_AGENT_PREFIX));
}

bool SchedulerWidget::wantsDevice(const QString& device) const {
	return isSchedulerDevice(device) || (!selectedAgent().isEmpty() && device == scriptingAgent());
}

bool SchedulerWidget::wantsProperty(const QString& device, const QString& name) const {
	if (wantsDevice(device)) {
		return true;
	}
	if (selectedAgent().isEmpty()) {
		return false;
	}
	if (device == mountAgent()) {
		return name.isEmpty() || name == GEOGRAPHIC_COORDINATES_PROPERTY_NAME;
	}
	return device == imagerAgent() &&
		(name.isEmpty() || name == AGENT_START_PROCESS_PROPERTY_NAME || name == AGENT_IMAGER_STATS_PROPERTY_NAME || name == AGENT_IMAGER_BATCH_PROPERTY_NAME);
}

bool SchedulerWidget::isRunning() const {
	auto it = m_properties.find(P_STATE);
	return it != m_properties.end() && it->state == SCHEDULER_BUSY;
}

// AGENT_PAUSE_PROCESS is Busy with PAUSE_WAIT on while the scheduler is paused
bool SchedulerWidget::isPaused() const {
	auto it = m_properties.find(P_PAUSE_PROCESS);
	return it != m_properties.end() && it->state == SCHEDULER_BUSY && it->on(AGENT_PAUSE_PROCESS_WAIT_ITEM_NAME);
}

QString SchedulerWidget::runningTask() const {
	return current_run(m_properties.value(P_CURRENT).text(AGENT_SCHEDULER_CURRENT_CURRENT_ITEM_NAME)).second;
}

// MARK: Control panel

/* a button in the color of a property state, as the buttons of the other tabs; the state is kept, as the
   panel is updated often and a style sheet is expensive to set */
static void set_button_state(QPushButton *button, int state) {
	QVariant shown = button->property("state");
	if (shown.isValid() && shown.toInt() == state) return;
	button->setProperty("state", state);
	switch (state) {
		case SCHEDULER_BUSY: set_busy(button); break;
		case SCHEDULER_ALERT: set_alert(button); break;
		default: set_ok(button); break;
	}
	button->setStyleSheet(button->styleSheet() + " * {min-width: 30px;}");
}

void SchedulerWidget::buildControlPanel() {
	m_control_panel = new QWidget();
	m_control_panel->setObjectName("SchedulerControl");
	QGridLayout *layout = new QGridLayout(m_control_panel);
	layout->setAlignment(Qt::AlignTop);
	int row = 0;

	m_agent_select = new QComboBox();
	m_agent_select->setObjectName("SchedulerAgentSelect");
	m_agent_select->setToolTip("The Scheduler Agent; it runs its tasks in the Scripting Agent of its own server");
	layout->addWidget(m_agent_select, row++, 0, 1, 3);
	connect(m_agent_select, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SchedulerWidget::onAgentSelected);

	m_start_button = new QPushButton("Start");
	m_start_button->setIcon(QIcon(":resource/play.png"));
	m_start_button->setToolTip("Run the startup hook, then schedule the tasks; during a stop after the running task, keep the scheduler running");
	m_pause_button = new QPushButton("Pause");
	m_pause_button->setIcon(QIcon(":resource/pause.png"));
	m_pause_button->setToolTip("Pause the running task before its next operation and start nothing new until resumed;\nthe unsafe, night end and shutdown hooks still run");
	m_stop_button = new QPushButton("Stop");
	m_stop_button->setIcon(QIcon(":resource/stop.png"));
	m_stop_button->setToolTip("Let the running task finish, then run the shutdown hook and stop");
	m_abort_button = new QPushButton("Abort");
	m_abort_button->setIcon(QIcon(":resource/stop.png"));
	m_abort_button->setToolTip("Abort the running task at once, run the shutdown hook and stop");
	m_abort_task_button = new QPushButton("Abort task");
	m_abort_task_button->setIcon(QIcon(":resource/stop.png"));
	m_abort_task_button->setToolTip("Abort only the running task and go on with the next one;\nthe task is not run again until it is reset or edited");
	QHBoxLayout *buttons = new QHBoxLayout();
	buttons->setContentsMargins(0, 0, 0, 0);
	for (QPushButton *button : { m_start_button, m_pause_button, m_stop_button, m_abort_task_button, m_abort_button }) {
		set_button_state(button, SCHEDULER_OK);
		buttons->addWidget(button);
	}
	connect(m_start_button, &QPushButton::clicked, this, [this]() {
		send({ SchedulerRequest::switches1(selectedAgent(), P_START_PROCESS, AGENT_SCHEDULER_START_ITEM_NAME) });
	});
	connect(m_pause_button, &QPushButton::clicked, this, [this]() {
		send({ SchedulerRequest::switches1(selectedAgent(), P_PAUSE_PROCESS, AGENT_PAUSE_PROCESS_WAIT_ITEM_NAME, !isPaused()) });
	});
	connect(m_stop_button, &QPushButton::clicked, this, [this]() {
		send({ SchedulerRequest::switches1(selectedAgent(), P_ABORT_PROCESS, AGENT_SCHEDULER_GRACEFUL_STOP_ITEM_NAME) });
	});
	connect(m_abort_task_button, &QPushButton::clicked, this, &SchedulerWidget::abortTask);
	connect(m_abort_button, &QPushButton::clicked, this, [this]() {
		if (QMessageBox::question(m_control_panel, "Abort scheduler", "Abort the running task and stop the scheduler?") == QMessageBox::Yes) {
			send({ SchedulerRequest::switches1(selectedAgent(), P_ABORT_PROCESS, AGENT_ABORT_PROCESS_ITEM_NAME) });
		}
	});

	// the gap between the sections, 10 px with the spacing of the rows as in the other tabs
	layout->addItem(new QSpacerItem(1, 4), row++, 0);

	QLabel *title = new QLabel("Scheduler:");
	title->setStyleSheet("font-weight: bold;");
	layout->addWidget(title, row, 0);
	m_state_label = new QLabel();
	m_state_label->setObjectName("SchedulerState");
	layout->addWidget(m_state_label, row++, 1, 1, 2, Qt::AlignRight);

	// the rows of the status are always there, a value that is not known is a dash: nothing below moves
	auto value_label = [](const char *name) {
		QLabel *label = new QLabel();
		label->setObjectName(name);
		label->setTextFormat(Qt::RichText);
		label->setTextInteractionFlags(Qt::TextSelectableByMouse);
		return label;
	};
	m_now_label = value_label("SchedulerNow");
	m_now_label->setToolTip("The running run, its times in UTC and the time left, or why nothing runs");
	m_next_label = value_label("SchedulerNext");
	m_next_label->setToolTip("The next run of the night plan, its times in UTC and when it starts");
	m_tonight_label = value_label("SchedulerTonight");
	m_tonight_label->setToolTip("The runs of the tasks and of the hooks left in the night plan and their time, the sunset and the sunrise at the site");
	const QList<QPair<QString, QLabel *>> rows = { { "Now", m_now_label }, { "Next", m_next_label }, { "Tonight", m_tonight_label } };
	for (const auto& entry : rows) {
		QLabel *name = new QLabel(entry.first);
		name->setStyleSheet("color: #8c8c8c;");
		name->setContentsMargins(12, 0, 0, 0);
		layout->addWidget(name, row, 0, Qt::AlignTop);
		layout->addWidget(entry.second, row++, 1, 1, 2, Qt::AlignTop);
	}

	// the state above says which of the buttons make sense
	layout->addLayout(buttons, row++, 0, 1, 3);

	layout->addItem(new QSpacerItem(1, 4), row++, 0);

	title = new QLabel("Task progress:");
	title->setStyleSheet("font-weight: bold;");
	layout->addWidget(title, row, 0);
	m_task_status = new QLabel();
	m_task_status->setObjectName("SchedulerTaskStatus");
	layout->addWidget(m_task_status, row++, 1, 1, 2, Qt::AlignRight);
	m_exposure_progress = new QProgressBar();
	m_exposure_progress->setObjectName("SchedulerExposure");
	layout->addWidget(m_exposure_progress, row++, 0, 1, 3);
	m_batch_progress = new QProgressBar();
	m_batch_progress->setObjectName("SchedulerBatch");
	layout->addWidget(m_batch_progress, row++, 0, 1, 3);
	m_sequence_progress = new QProgressBar();
	m_sequence_progress->setObjectName("SchedulerProgress");
	layout->addWidget(m_sequence_progress, row++, 0, 1, 3);
	m_sequence_label = new QLabel();
	m_sequence_label->setObjectName("SchedulerSequence");
	m_sequence_label->setWordWrap(true);
	layout->addWidget(m_sequence_label, row++, 0, 1, 3);
	resetProgress();

	// the results as tiles of the same width, one number each
	m_tiles = new QWidget();
	QHBoxLayout *tiles = new QHBoxLayout(m_tiles);
	tiles->setContentsMargins(0, 0, 0, 0);
	tiles->setSpacing(6);
	struct Tile { const char *name, *caption, *tip; };
	const QList<Tile> captions = {
		{ "SchedulerCountTasks", "tasks", "The tasks of the list, the hook tasks left out" },
		{ "SchedulerCountDone", "done", "The tasks of the list that are done, urgent ones too" },
		{ "SchedulerCountFailed", "failed", "The tasks of the list that failed, urgent ones too" },
		{ "SchedulerCountOneOffDone", "one-off done", "The one-off tasks that succeeded: submitted once, they leave the list when they end" },
		{ "SchedulerCountOneOffFailed", "one-off failed", "The one-off tasks that failed: submitted once, they leave the list when they end" },
	};
	for (const Tile& caption : captions) {
		QFrame *tile = new QFrame();
		tile->setToolTip(caption.tip);
		tile->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		tile->setStyleSheet("QFrame { background: #2c2c2c; border: 1px solid #3a3a3a; border-radius: 4px; }");
		QVBoxLayout *tile_layout = new QVBoxLayout(tile);
		tile_layout->setContentsMargins(2, 1, 2, 1);
		tile_layout->setSpacing(0);
		QLabel *value = new QLabel();
		value->setObjectName(caption.name);
		QFont number = value->font();
		number.setBold(true);
		value->setFont(number);
		value->setAlignment(Qt::AlignCenter);
		value->setStyleSheet("border: none; background: transparent; padding: 0px;");
		QLabel *name = new QLabel(caption.caption);
		QFont small = name->font();
		small.setPointSizeF(small.pointSizeF() * 0.85);
		name->setFont(small);
		name->setAlignment(Qt::AlignCenter);
		name->setStyleSheet("border: none; background: transparent; padding: 0px; color: #8c8c8c;");
		tile_layout->addWidget(value);
		tile_layout->addWidget(name);
		tiles->addWidget(tile, 1);
		m_tile_values.append(value);
	}
	layout->addWidget(m_tiles, row++, 0, 1, 3);

	layout->addItem(new QSpacerItem(1, 4), row++, 0);
	title = new QLabel("Tonight:");
	title->setStyleSheet("font-weight: bold;");
	layout->addWidget(title, row, 0);
	m_semester_label = new QLabel();
	m_semester_label->setObjectName("SchedulerCurrentSemester");
	layout->addWidget(m_semester_label, row++, 1, 1, 2, Qt::AlignRight);
	m_chart = new SchedulerAltitudeChart();
	layout->addWidget(m_chart, row, 0, 1, 3);
	layout->setRowStretch(row++, 1);
}

// MARK: Pages

QWidget *SchedulerWidget::buildTasksPage() {
	QBoxLayout *layout;
	QFrame *page = makePage(&layout);

	m_tasks = makeList(column_titles(task_columns), SchedulerCardDelegate::TaskCard);
	m_tasks->setObjectName("SchedulerTasks");
	m_tasks->setContextMenuPolicy(Qt::CustomContextMenu);
	m_tasks->setToolTip("The tasks by task ID, in the order they were added, by state, by priority or by target type as chosen above, filtered by the text above; of tasks with the same priority and sky score the older one runs first.\nDouble click a task to edit it, press Escape, click the empty space or Ctrl+click the selected task to clear the selection.");
	connect(m_tasks, &QTreeWidget::itemActivated, this, &SchedulerWidget::onTaskActivated);
	connect(m_tasks, &QTreeWidget::currentItemChanged, this, [this]() { selectionChanged(m_tasks); });
	connect(m_tasks, &QTreeWidget::customContextMenuRequested, this, &SchedulerWidget::onTasksContextMenu);

	// the edits are kept when the editor is left, the way back to them
	m_unsaved_bar = new QFrame();
	m_unsaved_bar->setObjectName("SchedulerUnsavedBar");
	m_unsaved_bar->setFrameShape(QFrame::StyledPanel);
	QHBoxLayout *unsaved_layout = new QHBoxLayout(m_unsaved_bar);
	unsaved_layout->setContentsMargins(6, 2, 2, 2);
	QLabel *unsaved_icon = new QLabel();
	unsaved_icon->setObjectName("SchedulerUnsavedIcon");
	unsaved_icon->setPixmap(QPixmap(":resource/led-warn-orange.png"));
	// the icon close to its text, the buttons keep the spacing of the bar
	QHBoxLayout *unsaved_text_layout = new QHBoxLayout();
	unsaved_text_layout->setSpacing(0);
	unsaved_text_layout->addWidget(unsaved_icon);
	m_unsaved_label = new QLabel();
	m_unsaved_label->setObjectName("SchedulerUnsavedLabel");
	m_unsaved_label->setTextFormat(Qt::RichText);
	m_unsaved_label->setStyleSheet(QString("color: %1;").arg(STATE_BUSY_TEXT.name()));
	unsaved_text_layout->addWidget(m_unsaved_label, 1);
	unsaved_layout->addLayout(unsaved_text_layout, 1);
	QToolButton *resume = new QToolButton();
	resume->setText("Edit");
	resume->setIcon(QIcon(":resource/pencil.png"));
	resume->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	resume->setToolTip("Back to the editor and its changes");
	connect(resume, &QToolButton::clicked, this, &SchedulerWidget::showEditor);
	unsaved_layout->addWidget(resume);
	QToolButton *discard = new QToolButton();
	discard->setText("Discard");
	discard->setIcon(QIcon(":resource/delete.png"));
	discard->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	discard->setToolTip("Discard the changes, the editor shows the task as the scheduler has it");
	connect(discard, &QToolButton::clicked, this, &SchedulerWidget::discardEditorChanges);
	unsaved_layout->addWidget(discard);
	m_unsaved_bar->setVisible(false);
	layout->addWidget(m_unsaved_bar);
	// what the list shows and in which order, above it as in the history; the bar of the changes comes over it
	QHBoxLayout *view = new QHBoxLayout();
	m_tasks_filter = new SchedulerFilterField("SchedulerTasksFilter", "Filter by name or #ID");
	m_tasks_filter->setToolTip("Show only the tasks whose name contains this text, ignoring case,\nor by ID: \"#1\" shows the tasks whose ID starts with 1, as 1, 10 and 15, \"#1.\" only the task 1,\nor by project with the accounting on: \"@2026B-017\" shows the tasks of this project");
	connect(m_tasks_filter, &QLineEdit::textChanged, this, [this]() {
		filterTasks();
		// the selected task stays in sight when the filter is cleared
		if (m_tasks->currentItem()) m_tasks->scrollToItem(m_tasks->currentItem());
		else m_tasks->scrollToTop();
	});
	// half of the row, as wide as the filter of the history
	view->addWidget(m_tasks_filter, 1);
	QHBoxLayout *order = new QHBoxLayout();
	order->addStretch();
	view->addLayout(order, 1);
	layout->addLayout(view);
	layout->addWidget(m_tasks);
	m_tasks_agent_widgets.append(m_tasks);

	QHBoxLayout *buttons = new QHBoxLayout();
	// the icons are those of the buttons of the scheduler in the INDIGO web UI
	auto button = [&](const QString& icon, const QString& text, const QString& tooltip, std::function<void()> action) {
		QToolButton *b = new QToolButton();
		b->setText(text);
		b->setIcon(QIcon(icon));
		b->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
		b->setToolTip(tooltip);
		connect(b, &QToolButton::clicked, this, action);
		buttons->addWidget(b);
		m_tasks_agent_widgets.append(b);
		return b;
	};
	// a task can be written and saved to a file without an agent
	m_tasks_agent_widgets.removeOne(button(":resource/plus.png", "New", "Write a new task in the editor", [this]() {
		if (m_editor->confirmDiscard()) {
			m_editor->newTask();
			updateEditorRunning();
		}
		showEditor();
	}));
	button(":resource/pencil.png", "Edit", "Open the selected task in the editor", [this]() {
		QTreeWidgetItem *item = m_tasks->currentItem();
		editTask(selectedTask(), item ? item->data(0, ROLE_NAME).toString() : QString());
	});
	button(":resource/duplicate.png", "Duplicate", "Write a new task from a copy of the selected task", [this]() { duplicateTask(selectedTask()); });
	button(":resource/restart.png", "Reset", "Queue the task again with its run and retry counters cleared", [this]() { resetTask(selectedTask()); });
	button(":resource/delete.png", "", "Delete the task; a running task is aborted first", [this]() { deleteTask(selectedTask()); });
	// what works on the whole list, at the right end: the destructive actions apart from those of the selected task
	buttons->addStretch();
	QToolButton *manage = button(":resource/menu.png", "Manage", "Import, export, reset or delete all tasks, clear the history", []() {});
	manage->setObjectName("SchedulerManage");
	manage->setPopupMode(QToolButton::InstantPopup);
	QMenu *manage_menu = new QMenu(manage);
	manage_menu->addAction("Import tasks from files...", this, [this]() { onImportTasks(); })->setToolTip("Load tasks from .task files into the scheduler");
	manage_menu->addAction("Export tasks to folder...", this, [this]() { onExportTasks(); })->setToolTip("Save all tasks of the scheduler as .task files to a folder");
	manage_menu->addSeparator();
	manage_menu->addAction("Reset all tasks...", this, [this]() {
		if (QMessageBox::question(this, "Reset all tasks", "Reset the run and retry counters of all tasks?") == QMessageBox::Yes) {
			send({ SchedulerRequest::switches1(selectedAgent(), P_TASK_COMMAND, AGENT_SCHEDULER_TASK_COMMAND_RESET_ALL_ITEM_NAME) });
		}
	})->setToolTip("Reset every task; the running task is left alone");
	manage_menu->addAction("Delete all tasks...", this, [this]() {
		if (QMessageBox::question(this, "Delete all tasks", "Delete all tasks except the tasks used as hooks?\n\nThis can not be undone; export the tasks first to keep them.") == QMessageBox::Yes) {
			send({ SchedulerRequest::switches1(selectedAgent(), P_TASK_COMMAND, AGENT_SCHEDULER_TASK_COMMAND_DELETE_ALL_ITEM_NAME) });
		}
	})->setToolTip("Delete every task except the hook tasks; only while the scheduler is stopped");
	manage_menu->addSeparator();
	manage_menu->addAction("Clear history...", this, &SchedulerWidget::clearHistory)->setToolTip("Delete all entries of the run history and reset the one-off task counters; the tasks are not changed");
	manage_menu->setToolTipsVisible(true);
	manage->setMenu(manage_menu);
	// the order is a view of the list, it works without an agent
	QLabel *order_label = new QLabel("Order by");
	order_label->setObjectName("SchedulerTasksOrderLabel");
	order->addWidget(order_label);
	m_tasks_order = new QComboBox();
	m_tasks_order->setObjectName("SchedulerTasksOrder");
	m_tasks_order->addItem("ID", ORDER_BY_ID);
	m_tasks_order->addItem("State", ORDER_BY_STATE);
	m_tasks_order->addItem("Priority", ORDER_BY_PRIORITY);
	m_tasks_order->addItem("Target type", ORDER_BY_TARGET);
	m_tasks_order->setCurrentIndex(m_tasks_order->findData(m_tasks_order_by));
	m_tasks_order->setToolTip("The order of the tasks: by task ID, as they were added,\nor by state: the running task, the planned tasks by their start, the unplanned ones,\nthe disabled, failing and unreachable ones, the hook tasks and the finished ones last,\nor by priority: urgent, high, normal, low and the hook tasks last, the higher level first in each group,\nor by target type: the tasks with coordinates, with orbital elements and without coordinates, by state in each group,\nor by project while the project time accounting is on, by state in each project;\na click on the header of a group folds or unfolds it");
	order_label->setToolTip(m_tasks_order->toolTip());
	connect(m_tasks_order, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
		setTasksOrder(m_tasks_order->itemData(index).toInt());
		emit tasksOrderChanged(m_tasks_order_by);
	});
	order->addWidget(m_tasks_order);
	layout->addLayout(buttons);
	return page;
}

QWidget *SchedulerWidget::buildPlanPage() {
	m_plan = makeList(column_titles(row_columns), SchedulerCardDelegate::PlanCard);
	m_plan->setObjectName("SchedulerPlan");
	// the present time of the night bars
	QTimer *night_timer = new QTimer(m_plan);
	connect(night_timer, &QTimer::timeout, m_plan->viewport(), QOverload<>::of(&QWidget::update));
	night_timer->start(60 * 1000);
	m_plan->setToolTip("The forecast of the rest of the night: it assumes every run succeeds and takes its expected duration.\nDouble click a run to edit its task, press Escape, click the empty space or Ctrl+click the selected run to clear the selection.");
	connect(m_plan, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
		editTask(item->data(0, ROLE_TASK).toString(), item->data(0, ROLE_NAME).toString());
	});
	connect(m_plan, &QTreeWidget::currentItemChanged, this, [this]() { selectionChanged(m_plan); });
	QBoxLayout *layout;
	QFrame *page = makePage(&layout);
	layout->addWidget(m_plan);
	return page;
}

QWidget *SchedulerWidget::buildHistoryPage() {
	QBoxLayout *layout;
	QFrame *page = makePage(&layout);
	m_history = makeList(column_titles(row_columns), SchedulerCardDelegate::HistoryCard);
	m_history->setObjectName("SchedulerHistory");
	// a log: a selected run would do nothing, a double click opens its task without a selection
	m_history->setSelectionMode(QAbstractItemView::NoSelection);
	m_history->setToolTip("The finished runs, the unsafe holds and stops, and the changes of the project time accounting of the last nights, oldest first.\nDouble click a run to edit its task.");
	connect(m_history, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
		// the history has the task ID, also of a renamed task, and the name the task had when it ran
		editTask(item->data(0, ROLE_TASK).toString(), item->data(0, ROLE_NAME).toString(), item->text(R_KIND) == "urgent");
	});
	QHBoxLayout *view = new QHBoxLayout();
	m_history_filter = new SchedulerFilterField("SchedulerHistoryFilter", "Filter by name or #ID");
	m_history_filter->setToolTip("Show only the runs of the tasks whose name contains this text, ignoring case,\nor by ID: \"#1\" shows the runs of the tasks whose ID starts with 1, as 1, 10 and 15, \"#1.\" only those of the task 1,\nor by project with the accounting on: \"@2026B-017\" shows the runs, the hours, the adjustments and the balances of this project");
	connect(m_history_filter, &QLineEdit::textChanged, this, [this]() {
		filterHistory();
		m_history->scrollToBottom();
	});
	view->addWidget(m_history_filter, 1);
	// in the place of the order of the tasks, a widget has the spacing a stretch does not: the filters are as wide
	view->addWidget(new QWidget(), 1);
	layout->addLayout(view);
	layout->addWidget(m_history);
	return page;
}

/* the items of AGENT_SCHEDULER_SETTINGS that have a place on the page */
static const char *setting_items[][3] = {
	{ AGENT_SCHEDULER_SETTINGS_NIGHT_START_OFFSET_ITEM_NAME, "Night start offset (min)", "Shift of the night start for the night hooks; negative is earlier" },
	{ AGENT_SCHEDULER_SETTINGS_NIGHT_END_OFFSET_ITEM_NAME, "Night end offset (min)", "Shift of the night end for the night hooks; negative is earlier" },
	{ AGENT_SCHEDULER_SETTINGS_SETTING_WEIGHT_ITEM_NAME, "Setting soonest weight", "How strongly tasks whose constraints end soon are preferred within a priority class:\nup to 100 × weight points, 0 lets the level decide" },
	{ AGENT_SCHEDULER_SETTINGS_ALTITUDE_WEIGHT_ITEM_NAME, "Altitude weight", "How strongly targets near their own culmination are preferred within a priority class:\nup to 100 × weight points, 0 lets the level decide" },
	{ AGENT_SCHEDULER_SETTINGS_LOOKAHEAD_WEIGHT_ITEM_NAME, "Fewest good nights left weight", "How strongly targets with few good nights left are preferred within a priority class:\n100 / good nights left × weight points, under best visibility as quality points of every run; 0 is off" },
	{ AGENT_SCHEDULER_SETTINGS_LOOKAHEAD_NIGHTS_ITEM_NAME, "Good nights counted ahead", "The nights over which the good nights of a target are counted\nfor the fewest good nights left weight" },
	{ AGENT_SCHEDULER_SETTINGS_MIN_ALTITUDE_ITEM_NAME, "Minimum altitude (°)", "Targets are scheduled only above this altitude; a task's own @altitude can only raise it.\nA task whose target never gets above it is unreachable" },
	{ AGENT_SCHEDULER_SETTINGS_MAX_ALTITUDE_ITEM_NAME, "Maximum altitude (°)", "Targets are scheduled only below this altitude, for example to avoid the zenith.\nA task whose target never gets below it is unreachable" },
	{ AGENT_SCHEDULER_SETTINGS_VISIBILITY_FLIP_PENALTY_ITEM_NAME, "Best visibility: meridian flip penalty (min)", "Best visibility only: the minutes of full-quality imaging given up to avoid one meridian flip,\n0 switches the cost off; ignored while the flip is disabled" },
	{ AGENT_SCHEDULER_SETTINGS_SAFE_DELAY_ITEM_NAME, "Safe delay (min)", "How long the conditions must be safe without interruption\nbefore the unsafe hold ends or a waiting start begins" },
	{ AGENT_SCHEDULER_SETTINGS_IDLE_HOOK_DELAY_ITEM_NAME, "Idle hook delay (min)", "Time without an eligible task before the Idle hook runs" },
	{ AGENT_SCHEDULER_SETTINGS_IDLE_CHECK_INTERVAL_ITEM_NAME, "Check interval (s)", "How often the scheduler checks the constraints while it waits,\nand checks for urgent tasks while a task runs" },
	{ AGENT_SCHEDULER_SETTINGS_START_TIMEOUT_ITEM_NAME, "Start timeout (s)", "Time allowed for a started task's sequence to begin" },
	{ AGENT_SCHEDULER_SETTINGS_STOP_TIMEOUT_ITEM_NAME, "Stop timeout (s)", "Time allowed for an aborted sequence and its agents to stop" },
	{ AGENT_SCHEDULER_SETTINGS_CONDITIONS_HOLD_ITEM_NAME, "Sky conditions hold (min)", "How long a transparency, sky brightness or seeing reading must meet\nthe limit of a task without interruption before the task can start" },
	{ AGENT_SCHEDULER_SETTINGS_CONDITIONS_STALE_ITEM_NAME, "Sky conditions stale after (min)", "A reading of the Auxiliary Agent older than this counts as missing:\nthe transparency is then assumed clear, a missing sky brightness or seeing passes" },
};

/* the tool tips of the items of AGENT_SCHEDULER_OPERATION_DURATIONS, the page shows the items
   of the agent with their labels */
static const char *duration_tips[][2] = {
	{ AGENT_SCHEDULER_OPERATION_DURATIONS_FRAME_OVERHEAD_ITEM_NAME, "Time added per frame in the duration estimate (download, saving, dithering)" },
	{ AGENT_SCHEDULER_OPERATION_DURATIONS_OPERATION_OVERHEAD_ITEM_NAME, "Time added per slew, centering, focus or guiding start in the duration estimate" },
};

static QString durationTip(const QString& name) {
	for (const auto& tip : duration_tips) {
		if (name == tip[0]) return tip[1];
	}
	return "Time the duration estimate counts for each such operation of a task";
}

/* a column of the page as the settings of the other tabs of Ain: bold section titles,
   the labels on the left, the values in the last column */
static QGridLayout *makeSettingsColumn() {
	QGridLayout *layout = new QGridLayout();
	layout->setAlignment(Qt::AlignTop);
	layout->setColumnStretch(0, 3);
	layout->setColumnStretch(1, 1);
	layout->setColumnStretch(2, 1);
	layout->setColumnStretch(3, 1);
	return layout;
}

static QLabel *addSection(QGridLayout *layout, int *row, const QString& title) {
	if (*row > 0) {
		layout->addItem(new QSpacerItem(1, 10, QSizePolicy::Minimum, QSizePolicy::Fixed), (*row)++, 0);
	}
	QLabel *label = new QLabel(title);
	label->setStyleSheet("QLabel { font-weight: bold; }");
	layout->addWidget(label, (*row)++, 0, 1, 4);
	return label;
}

/* a spin box for an item of AGENT_SCHEDULER_SETTINGS, with its label on the left */
void SchedulerWidget::addSetting(QGridLayout *grid, int *row, const char *name) {
	for (const auto& item : setting_items) {
		if (strcmp(item[0], name)) continue;
		QLabel *label = new QLabel(QString(item[1]) + ":");
		label->setToolTip(item[2]);
		grid->addWidget(label, *row, 0, 1, 2);
		QDoubleSpinBox *spin = new QDoubleSpinBox();
		spin->setObjectName(QString("SchedulerSetting_") + name);
		spin->setToolTip(item[2]);
		spin->setKeyboardTracking(false);
		spin->setEnabled(false);
		connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &SchedulerWidget::sendSettings);
		grid->addWidget(spin, (*row)++, 2, 1, 2);
		m_settings[name] = spin;
		m_setting_labels[name] = label;
	}
}

/* a page with one column as the settings of the other tabs, it scrolls when it is not tall enough */
static QFrame *makeSettingsPage(QGridLayout *layout) {
	QBoxLayout *page_layout;
	QFrame *page = makePage(&page_layout);
	page_layout->setContentsMargins(0, 0, 0, 0);
	QWidget *content = new QWidget();
	content->setLayout(layout);
	QScrollArea *scroll = new QScrollArea();
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setWidget(content);
	scroll->setWidgetResizable(true);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	page_layout->addWidget(scroll);
	return page;
}

/* the hook tasks and when they run, like the rest of Ain every change is sent to the agent right away */
QWidget *SchedulerWidget::buildHooksPage() {
	QGridLayout *layout = makeSettingsColumn();
	int row = 0;

	addSection(layout, &row, "Event hooks:");
	for (const auto& hook : hook_items) {
		QComboBox *box = new QComboBox();
		box->setEditable(true);
		box->setInsertPolicy(QComboBox::NoInsert);
		if (strcmp(hook[0], AGENT_SCHEDULER_HOOKS_DEFAULTS_ITEM_NAME) == 0) {
			box->setToolTip("The stored task whose setter steps run in front of every scheduled task, so that each task starts\n"
				"from the same equipment state; a task with @defaults no and the hooks run without them.\n"
				"Only setters are allowed: no captures, waits, slews or focusing");
		} else {
			box->setToolTip("The stored task that runs at this moment; a hook task is never scheduled as an ordinary task");
		}
		connect(box, QOverload<int>::of(&QComboBox::activated), this, &SchedulerWidget::sendHooks);
		connect(box->lineEdit(), &QLineEdit::editingFinished, this, &SchedulerWidget::sendHooks);
		box->setObjectName(QString("SchedulerHook_") + hook[0]);
		m_hooks[hook[0]] = box;
		QLabel *label = new QLabel(QString(hook[1]) + ":");
		m_hook_labels[hook[0]] = label;
		layout->addWidget(label, row, 0, 1, 2);
		layout->addWidget(box, row++, 2, 1, 2);
	}

	addSection(layout, &row, "Hook timing:");
	m_night = new QComboBox();
	m_night->setObjectName("SchedulerNight");
	m_night->setToolTip("How dark it must be for the night of the night hooks; each task keeps its own @twilight");
	connect(m_night, QOverload<int>::of(&QComboBox::activated), this, [this]() {
		send({ SchedulerRequest::switches1(selectedAgent(), P_NIGHT, m_night->currentData().toString()) });
	});
	layout->addWidget(new QLabel("Night limit:"), row, 0, 1, 2);
	layout->addWidget(m_night, row++, 2, 1, 2);
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_NIGHT_START_OFFSET_ITEM_NAME);
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_NIGHT_END_OFFSET_ITEM_NAME);
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_IDLE_HOOK_DELAY_ITEM_NAME);
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_SAFE_DELAY_ITEM_NAME);
	return makeSettingsPage(layout);
}

QWidget *SchedulerWidget::buildSettingsPage() {
	// like the rest of Ain, every change is sent to the agent right away
	QGridLayout *layout = makeSettingsColumn();
	int row = 0;

	addSection(layout, &row, "Observation data:");
	for (const char *item : { AGENT_SCHEDULER_DATA_OBJECT_ITEM_NAME, AGENT_SCHEDULER_DATA_FITS_ITEM_NAME, AGENT_SCHEDULER_DATA_FOLDER_ITEM_NAME, AGENT_SCHEDULER_DATA_PROJECT_ITEM_NAME }) {
		QCheckBox *check = new QCheckBox();
		check->setObjectName(QString("SchedulerData_") + item);
		connect(check, &QCheckBox::clicked, this, [this]() {
			SchedulerRequest data;
			data.type = SchedulerRequest::Switch;
			data.device = selectedAgent();
			data.property = P_DATA;
			for (auto it = m_data.begin(); it != m_data.end(); ++it) {
				data.items.append(it.key());
				data.switches.append(it.value()->isChecked());
			}
			send({ data });
		});
		m_data[item] = check;
		layout->addWidget(check, row++, 0, 1, 4);
	}
	m_data[AGENT_SCHEDULER_DATA_OBJECT_ITEM_NAME]->setText("Task name as object name");
	m_data[AGENT_SCHEDULER_DATA_FITS_ITEM_NAME]->setText("Task FITS keywords (SCHTASK, SCHRUN, SCHNIGHT...)");
	m_data[AGENT_SCHEDULER_DATA_FOLDER_ITEM_NAME]->setText("Folder per task (in the base subfolder)");
	m_data[AGENT_SCHEDULER_DATA_PROJECT_ITEM_NAME]->setText("Folder per project (named after @project, the task folder inside it)");
	m_data[AGENT_SCHEDULER_DATA_PROJECT_ITEM_NAME]->setToolTip(
		"Every task with @project saves into a subfolder named after its project;\n"
		"with Folder per task too, the task folder is inside it: <project>/<task>.\n"
		"A task without @project gets no project folder.");
	m_data_dir = new QLineEdit();
	m_data_dir->setObjectName("SchedulerDataDir");
	m_data_dir->setPlaceholderText("scheduler/%-N");
	m_data_dir->setToolTip(
		"Subfolder of the task folders, relative to the folder of the Imager Agent (CCD_LOCAL_MODE.DIR),\n"
		"with the placeholders of the subfolder template, like %-N for the night;\n"
		"empty puts the task folders in the folder of the Imager Agent.\n"
		"Older schedulers take an absolute folder.");
	connect(m_data_dir, &QLineEdit::editingFinished, this, [this]() {
		QString base = m_data_dir->text().trimmed();
		if (base != m_properties.value(P_DATA_DIR).text(AGENT_SCHEDULER_DATA_DIR_BASE_ITEM_NAME)) {
			send({ SchedulerRequest::text(selectedAgent(), P_DATA_DIR, AGENT_SCHEDULER_DATA_DIR_BASE_ITEM_NAME, base) });
		}
	});
	// a path, it takes the width of the page after its label
	QHBoxLayout *data_dir_layout = new QHBoxLayout();
	QLabel *data_dir_label = new QLabel("Base subfolder:");
	data_dir_label->setObjectName("SchedulerDataDirLabel");
	data_dir_label->setToolTip(m_data_dir->toolTip());
	data_dir_layout->addWidget(data_dir_label);
	data_dir_layout->addWidget(m_data_dir, 1);
	layout->addLayout(data_dir_layout, row++, 0, 1, 4);

	addSection(layout, &row, "Task selection:");
	m_strategy = new QComboBox();
	m_strategy->setObjectName("SchedulerStrategy");
	m_strategy->setToolTip(
		"Compact: the best task starts as soon as one can run, the night fills from dusk.\n"
		"Best visibility: the scheduler plans the whole night, never with fewer runs than compact,\n"
		"and places the runs where their targets stand highest; it may wait for a planned run.");
	connect(m_strategy, QOverload<int>::of(&QComboBox::activated), this, [this]() {
		send({ SchedulerRequest::switches1(selectedAgent(), P_STRATEGY, m_strategy->currentData().toString()) });
	});
	m_strategy_label = new QLabel("Strategy:");
	m_strategy_label->setToolTip(m_strategy->toolTip());
	layout->addWidget(m_strategy_label, row, 0, 1, 2);
	layout->addWidget(m_strategy, row++, 2, 1, 2);
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_SETTING_WEIGHT_ITEM_NAME);
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_ALTITUDE_WEIGHT_ITEM_NAME);
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_LOOKAHEAD_WEIGHT_ITEM_NAME);
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_LOOKAHEAD_NIGHTS_ITEM_NAME);
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_VISIBILITY_FLIP_PENALTY_ITEM_NAME);

	addSection(layout, &row, "Target altitude:");
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_MIN_ALTITUDE_ITEM_NAME);
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_MAX_ALTITUDE_ITEM_NAME);

	// the @transparency, @sky and @seeing limits of the tasks, hidden for an agent without them
	m_conditions_title = addSection(layout, &row, "Sky conditions:");
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_CONDITIONS_HOLD_ITEM_NAME);
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_CONDITIONS_STALE_ITEM_NAME);

	m_safety_title = addSection(layout, &row, "Safety:");
	m_safety_missing = new QComboBox();
	m_safety_missing->setObjectName("SchedulerSafetyMissing");
	m_safety_missing->setToolTip(
		"What no safety information means: no Auxiliary Agent, no AGENT_AUX_SAFETY or an Idle light.\n"
		"Treated as unsafe, the scheduler holds until a safe signal arrives.");
	connect(m_safety_missing, QOverload<int>::of(&QComboBox::activated), this, [this]() {
		send({ SchedulerRequest::switches1(selectedAgent(), P_SAFETY_MISSING, m_safety_missing->currentData().toString()) });
	});
	m_safety_missing_label = new QLabel("Missing safety information:");
	m_safety_missing_label->setToolTip(m_safety_missing->toolTip());
	layout->addWidget(m_safety_missing_label, row, 0, 1, 2);
	layout->addWidget(m_safety_missing, row++, 2, 1, 2);

	addSection(layout, &row, "Timings:");
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_IDLE_CHECK_INTERVAL_ITEM_NAME);
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_START_TIMEOUT_ITEM_NAME);
	addSetting(layout, &row, AGENT_SCHEDULER_SETTINGS_STOP_TIMEOUT_ITEM_NAME);

	// the items of AGENT_SCHEDULER_OPERATION_DURATIONS, hidden for an agent without it
	m_durations_title = addSection(layout, &row, "Task duration estimate:");
	m_durations_title->setObjectName("SchedulerDurationsTitle");
	m_durations_layout = makeSettingsColumn();
	m_durations_layout->setContentsMargins(0, 0, 0, 0);
	layout->addLayout(m_durations_layout, row++, 0, 1, 4);

	// the settings of a newer agent
	layout->addItem(new QSpacerItem(1, 10, QSizePolicy::Minimum, QSizePolicy::Fixed), row++, 0);
	m_other_title = new QLabel("Other:");
	m_other_title->setStyleSheet("QLabel { font-weight: bold; }");
	m_other_title->hide();
	layout->addWidget(m_other_title, row++, 0, 1, 4);
	m_other_layout = makeSettingsColumn();
	m_other_layout->setContentsMargins(0, 0, 0, 0);
	layout->addLayout(m_other_layout, row++, 0, 1, 4);
	return makeSettingsPage(layout);
}

void SchedulerWidget::sendHooks() {
	// only the hook picked or typed in is sent changed, the others keep the value of the agent,
	// so that a box showing a stale name never overwrites a hook set by the task ID
	const SchedulerProperty hooks = m_properties.value(P_HOOKS);
	QObject *source = sender();
	QStringList items, values;
	bool changed = false;
	// the event hooks and the restore defaults task
	for (auto it = m_hooks.cbegin(); it != m_hooks.cend(); ++it) {
		const QByteArray name = it.key().toUtf8();
		if (!hasHook(hooks, name.constData())) continue;
		QComboBox *box = it.value();
		QString value = hooks.text(it.key());
		bool edited = source ? (source == box || source == box->lineEdit()) : box->currentText().trimmed() != hookDisplay(value);
		if (edited) value = hookValue(box->currentText());
		changed |= value != hooks.text(it.key());
		items.append(it.key());
		values.append(value);
	}
	if (changed) {
		send({ SchedulerRequest::text(selectedAgent(), P_HOOKS, items, values) });
	}
}

void SchedulerWidget::sendSettings() {
	// only the items of the agent, an older one does not have all of them
	const SchedulerProperty property = m_properties.value(P_SETTINGS);
	SchedulerRequest settings;
	settings.type = SchedulerRequest::Number;
	settings.device = selectedAgent();
	settings.property = P_SETTINGS;
	for (const SchedulerItem& item : property.items) {
		if (m_settings.contains(item.name)) {
			settings.items.append(item.name);
			settings.numbers.append(m_settings[item.name]->value());
		}
	}
	if (!settings.items.isEmpty()) {
		send({ settings });
	}
}

void SchedulerWidget::sendDurations() {
	const SchedulerProperty property = m_properties.value(P_DURATIONS);
	SchedulerRequest durations;
	durations.type = SchedulerRequest::Number;
	durations.device = selectedAgent();
	durations.property = P_DURATIONS;
	for (const SchedulerItem& item : property.items) {
		if (m_durations.contains(item.name)) {
			durations.items.append(item.name);
			durations.numbers.append(m_durations[item.name]->value());
		}
	}
	if (!durations.items.isEmpty()) {
		send({ durations });
	}
}

// MARK: Properties

void SchedulerWidget::onAgentSelected(int index) {
	Q_UNUSED(index);
	clearAgent();
	emit agentSelected(selectedAgent());
}

/* the tab with the projects and the order by project come and go with the accounting of the agent */
void SchedulerWidget::onAccountingChanged(const SchedulerAccountingChange& change) {
	if (change.what & (SchedulerAccountingChange::Mode | SchedulerAccountingChange::Semesters | SchedulerAccountingChange::Current)) {
		showCurrentSemester();
	}
	if (change.what & SchedulerAccountingChange::Mode) {
		showProjectsTab();
		showTasksOrder();
		scheduleRefresh(REFRESH_TASKS);
		const QString hint = m_accounting->isEnabled() ? "Filter by name, #ID or @project" : "Filter by name or #ID";
		m_tasks_filter->setPlaceholderText(hint);
		m_history_filter->setPlaceholderText(hint);
	}
	if (change.what & (SchedulerAccountingChange::Mode | SchedulerAccountingChange::List)) {
		filterTasks();
		filterHistory();
	}
}

/* the semester the runs are charged to, over the chart; a light only when there is none, nothing while the accounting
   is off */
void SchedulerWidget::showCurrentSemester() {
	static const int MAX_NAME = 16;	// a longer name would make the panel wider, the tool-tip has all of it
	const SchedulerSemester *current = m_accounting->currentSemester();
	QString text, tip;
	if (m_accounting->isEnabled() && current) {
		QString name = current->name;
		if (name.size() > MAX_NAME) name = name.left(MAX_NAME - 1) + QString::fromUtf8("\u2026");
		text = "Semester " + name.toHtmlEscaped();
		if (current->end) text += ", " + m_accounting->timeLeft().toHtmlEscaped() + " left";
		tip = QString("The current semester %1, from %2 %3, in UTC.\nThe runs are charged to the hours the projects have in it")
			.arg(current->name, short_date(current->start), current->end ? "to " + short_date(current->end) : QString("with no end"));
	} else if (m_accounting->isEnabled()) {
		text = scheduler_led_html(SCHEDULER_ALERT) + " No current semester";
		tip = "The project time accounting is on but no semester is current, so no task starts";
	}
	m_semester_label->setText(text);
	m_semester_label->setToolTip(tip);
}

/* without an agent the tab stays as the other ones, so that a lost connection does not take away the page the user
   reads */
void SchedulerWidget::showProjectsTab() {
	int at = m_tabs->indexOf(m_projects_page);
	if (m_accounting->isAvailable() && at < 0) {
		m_tabs->insertTab(m_tabs->indexOf(m_history_page), m_projects_page, "Projects");
		m_projects_page->setEnabled(m_properties.contains(P_STATE));
	} else if (!m_accounting->isAvailable() && at >= 0 && m_properties.contains(P_STATE)) {
		m_tabs->removeTab(at);
		m_projects_page->setParent(this);
		m_projects_page->hide();
	}
}

void SchedulerWidget::showProjectTasks(const QString& project) {
	m_editor_origin = nullptr;
	showTaskList();
	m_tasks_filter->setText("@" + project);
	m_tabs->setCurrentWidget(m_tasks_stack);
}

/* a project the agent does not know is offered to be added */
void SchedulerWidget::showProject(const QString& project) {
	m_tabs->setCurrentWidget(m_projects_page);
	if (m_accounting->project(project)) m_projects_page->selectProject(project);
	else m_projects_page->newProject(project);
}

void SchedulerWidget::showProjectHistory(const QString& project) {
	m_history_filter->setText("@" + project);
	m_tabs->setCurrentWidget(m_history_page);
}

void SchedulerWidget::clearAgent() {
	m_accounting->setAgent(selectedAgent());
	m_accounting->clear();
	// the task of the editor was stored in the agent that is left
	m_editor->forgetStoredTask();
	m_properties.clear();
	m_aborting_task = false;
	m_rows.clear();
	m_sequence_state = SchedulerProperty();
	m_step_state = SchedulerProperty();
	m_loop_state = SchedulerProperty();
	m_imager_process = SchedulerProperty();
	m_imager_stats = SchedulerProperty();
	m_imager_batch = SchedulerProperty();
	m_site = SchedulerProperty();
	m_progress_current.clear();
	m_progress_shown = false;
	m_task_started = false;
	m_task_finished = false;
	m_exposure_running = false;
	m_task_percent = 0;
	resetProgress();
	m_pending_property.clear();
	m_messages.clear();
	updateState();
	updateTasks();
	updatePlan();
	updateHistory();
	updateSettings();
	handleScripting(SchedulerProperty());
	updateChart();
}

void SchedulerWidget::noteMessage(const QString& device, const QString& property, const QString& message) {
	if (device != selectedAgent() || message.isEmpty()) {
		return;
	}
	if (SchedulerAccounting::handles(property)) {
		m_accounting->noteMessage(property, message);
		return;
	}
	if (!m_result_property.isEmpty() && property == m_result_property) {
		m_result_property.clear();
		m_editor->setResult(m_result_ok, message);
		updateUnsavedBar();
		return;
	}
	m_messages[property] = message;
}

void SchedulerWidget::defineProperty(const SchedulerProperty& property) {
	if (isSchedulerDevice(property.device) && m_agent_select->findData(property.device) < 0) {
		m_agent_select->addItem(property.device, property.device);
	}
	if (property.device == selectedAgent()) {
		handleProperty(property);
	} else if (property.device == scriptingAgent()) {
		handleScripting(property);
	} else if (property.device == imagerAgent()) {
		handleImager(property);
	} else if (property.device == mountAgent()) {
		handleMount(property);
	}
}

void SchedulerWidget::updateProperty(const SchedulerProperty& property) {
	if (property.device == selectedAgent()) {
		handleProperty(property);
	} else if (property.device == scriptingAgent()) {
		handleScripting(property);
	} else if (property.device == imagerAgent()) {
		handleImager(property);
	} else if (property.device == mountAgent()) {
		handleMount(property);
	}
}

void SchedulerWidget::deleteProperty(const QString& device, const QString& property) {
	// the properties of a device that goes away are deleted one by one, INFO only then
	QString name = property == INFO_PROPERTY_NAME ? QString() : property;
	if (device == selectedAgent() && SchedulerAccounting::handles(name)) {
		m_accounting->remove(name);
	} else if (device == selectedAgent()) {
		// the task of the editor is deleted, or its agent is gone; a renamed task is defined
		// again under its new name right after
		if (name.isEmpty() || (isTaskProperty(name) && m_properties.value(name).label.compare(m_editor->serverName(), Qt::CaseInsensitive) == 0)) {
			m_editor->forgetStoredTask();
		}
		if (name.isEmpty()) {
			// the agent is gone, or the host clears it
			m_properties.clear();
			m_aborting_task = false;
			m_rows.clear();
			m_accounting->clear();
		} else {
			m_properties.remove(name);
			m_rows.remove(name);
			if (isTaskProperty(name)) scheduleRefresh(REFRESH_HOOKS);
		}
		// the task list is deleted to be defined again with a new task, it is shown again then
		if (name.isEmpty()) {
			updateState();
			updateTasks();
			updatePlan();
			updateHistory();
		}
	} else if (device == scriptingAgent() && name.isEmpty()) {
		handleScripting(SchedulerProperty());
	} else if (device == imagerAgent() && name.isEmpty()) {
		m_imager_process = SchedulerProperty();
		m_imager_stats = SchedulerProperty();
		m_imager_batch = SchedulerProperty();
	} else if (device == mountAgent() && (name.isEmpty() || name == GEOGRAPHIC_COORDINATES_PROPERTY_NAME)) {
		m_site = SchedulerProperty();
		updateChart();
	}
	if (name.isEmpty() && isSchedulerDevice(device)) {
		int index = m_agent_select->findData(device);
		if (index >= 0) {
			m_agent_select->removeItem(index);
		}
	}
}

/* The rows of AGENT_SCHEDULER_TASKS, one item per task after the HEADER, and of AGENT_SCHEDULER_PLAN
   and AGENT_SCHEDULER_HISTORY, the lines of ENTRIES, oldest first */
static QList<QStringList> view_rows(const SchedulerProperty& property) {
	QStringList lines;
	if (property.name == P_TASKS) {
		for (const SchedulerItem& item : property.items) {
			if (item.name != AGENT_SCHEDULER_TASKS_HEADER_ITEM_NAME) lines.append(item.text);
		}
		return table_rows(property.text(AGENT_SCHEDULER_TASKS_HEADER_ITEM_NAME), lines, task_columns);
	}
	if (property.name == P_PLAN) {
		lines = property.text(AGENT_SCHEDULER_PLAN_ENTRIES_ITEM_NAME).split('\n', Qt::SkipEmptyParts);
		return table_rows(property.text(AGENT_SCHEDULER_PLAN_HEADER_ITEM_NAME), lines, row_columns);
	}
	lines = property.text(AGENT_SCHEDULER_HISTORY_ENTRIES_ITEM_NAME).split('\n', Qt::SkipEmptyParts);
	return table_rows(property.text(AGENT_SCHEDULER_HISTORY_HEADER_ITEM_NAME), lines, row_columns);
}

void SchedulerWidget::handleProperty(const SchedulerProperty& property) {
	// with many projects and semesters these are most of the properties, they are kept only once
	if (SchedulerAccounting::handles(property.name)) {
		m_accounting->update(property);
		return;
	}
	m_properties[property.name] = property;
	const QString& name = property.name;
	if (name == P_TASKS || name == P_PLAN || name == P_HISTORY) {
		m_rows[name] = view_rows(property);
	}
	if (name == P_ABORT_PROCESS) {
		if (property.state != SCHEDULER_BUSY) m_aborting_task = false;
		else if (property.on(AGENT_SCHEDULER_ABORT_TASK_ITEM_NAME)) m_aborting_task = true;
		else if (property.on(AGENT_ABORT_PROCESS_ITEM_NAME)) m_aborting_task = false;
	}
	if (name == P_START_PROCESS || name == P_ABORT_PROCESS || name == P_PAUSE_PROCESS) {
		updateState();
	} else if (name == P_TASK_PROGRESS) {
		updateTaskProgress();
	} else if (name == P_STATE || name == P_CURRENT) {
		updateState();
		// another agent, without the accounting: it is known only when all its properties had the time to come
		if (name == P_STATE && !m_accounting->isAvailable() && m_tabs->indexOf(m_projects_page) >= 0) {
			QTimer::singleShot(2000, this, &SchedulerWidget::showProjectsTab);
		}
		updateEditorRunning();
		updateTaskProgress();
		scheduleRefresh(REFRESH_CHART);
	} else if (name == P_TASKS) {
		scheduleRefresh(REFRESH_TASKS | REFRESH_CHART);
	} else if (name == P_PLAN) {
		updatePlan();
		updateState();
		scheduleRefresh(REFRESH_CHART);
	} else if (name == P_HISTORY) {
		updateHistory();
		scheduleRefresh(REFRESH_CHART);
	} else if (name == P_SETTINGS) {
		updateSettings();
		scheduleRefresh(REFRESH_CHART);
	} else if (name == P_HOOKS || name == P_DURATIONS || name == P_NIGHT || name == P_STRATEGY || name == P_SAFETY_MISSING || name == P_DATA || name == P_DATA_DIR) {
		updateSettings();
	} else if (isTaskProperty(name)) {
		// a renamed task is defined again under its new name, after the task list may have come
		scheduleRefresh(REFRESH_CHART | REFRESH_HOOKS);
		// a stored task changed elsewhere, show it again unless it has local changes
		if (m_editor->serverName() == property.label && !m_editor->isModified() && name != m_pending_property) {
			QString text = property.text(AGENT_SCHEDULER_TASK_TASK_ITEM_NAME);
			if (text != m_editor->taskText()) {
				m_editor->loadTask(text, property.label);
				updateUnsavedBar();
				updateEditorRunning();
			}
		}
	}
	checkPendingResult(property);
}

void SchedulerWidget::scheduleRefresh(int what) {
	// each property comes in its own event: a short wait gathers the properties of a burst, the
	// list and the chart are built again a few times a second at most however fast the tasks come
	if (m_refresh == 0) {
		QTimer::singleShot(REFRESH_DELAY_MS, this, &SchedulerWidget::refresh);
	}
	m_refresh |= what;
}

void SchedulerWidget::refresh() {
	int what = m_refresh;
	m_refresh = 0;
	// updateTasks() also gives the hook choices again
	// the tile of the tasks leaves out the hook tasks of the list
	if (what & REFRESH_TASKS) { updateTasks(); updateState(); }
	else if (what & REFRESH_HOOKS) updateHookChoices();
	if (what & REFRESH_CHART) updateChart();
}

void SchedulerWidget::checkPendingResult(const SchedulerProperty& property) {
	if (m_pending_property.isEmpty() || property.name != m_pending_property) {
		return;
	}
	if (property.state == SCHEDULER_OK || property.state == SCHEDULER_ALERT) {
		m_pending_property.clear();
		QString message = m_messages.take(property.name);
		m_result_ok = property.state == SCHEDULER_OK;
		m_result_property = message.isEmpty() ? property.name : QString();
		m_editor->setResult(m_result_ok, message);
		updateUnsavedBar();
		updateEditorRunning();
	}
}

void SchedulerWidget::handleScripting(const SchedulerProperty& property) {
	if (property.name == "SEQUENCE_STATE") {
		m_sequence_state = property;
	} else if (property.name == "SEQUENCE_STEP_STATE") {
		m_step_state = property;
	} else if (property.name == "LOOP_0") {
		m_loop_state = property;
	} else if (!property.name.isEmpty()) {
		return;
	}

	updateTaskProgress();

	if (!m_step_state.name.isEmpty() && m_editor->isRunning()) {
		QVector<int> states;
		for (const SchedulerItem& item : m_step_state.items) {
			states.append(item.light);
		}
		int loop_step = m_loop_state.name.isEmpty() ? -1 : int(m_loop_state.number("STEP"));
		int loop_count = m_loop_state.name.isEmpty() ? 0 : int(m_loop_state.number("COUNT"));
		m_editor->showStepStates(states, loop_step, loop_count);
	}
}

static QString hms(double seconds) {
	int s = int(qMax(0.0, seconds) + 0.5);
	return QString("%1:%2:%3").arg(s / 3600, 2, 10, QChar('0')).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
}

static void setProgress(QProgressBar *bar, int max, int value, const QString& format) {
	bar->setRange(0, max);
	bar->setValue(value);
	bar->setFormat(format);
}

void SchedulerWidget::handleImager(const SchedulerProperty& property) {
	if (property.name == AGENT_START_PROCESS_PROPERTY_NAME) {
		m_imager_process = property;
	} else if (property.name == AGENT_IMAGER_STATS_PROPERTY_NAME) {
		m_imager_stats = property;
	} else if (property.name == AGENT_IMAGER_BATCH_PROPERTY_NAME) {
		m_imager_batch = property;
		return;
	} else {
		return;
	}
	updateExposureProgress();
}

void SchedulerWidget::handleMount(const SchedulerProperty& property) {
	if (property.name == GEOGRAPHIC_COORDINATES_PROPERTY_NAME) {
		m_site = property;
		updateChart();
	}
}

/* The chart shows the targets of the stored tasks, the runs of the night plan, and the
   task selected in the list and the running one over the others */
void SchedulerWidget::updateChart() {
	if (m_site.name.isEmpty() || m_site.item(GEOGRAPHIC_COORDINATES_LATITUDE_ITEM_NAME) == nullptr) {
		m_chart->setSite(false);
	} else {
		double longitude = m_site.number(GEOGRAPHIC_COORDINATES_LONGITUDE_ITEM_NAME);
		if (longitude > 180) longitude -= 360;
		m_chart->setSite(true, m_site.number(GEOGRAPHIC_COORDINATES_LATITUDE_ITEM_NAME), longitude);
	}


	// the @target of the stored tasks by name, J2000 "HH:MM:SS +DD:MM:SS"
	const QMap<QString, QString> texts = storedTaskTexts();
	QMap<QString, QString> task_targets;
	for (auto it = texts.begin(); it != texts.end(); ++it) {
		task_targets[it.key()] = SchedulerTask::fromText(it.value()).value("target");
	}
	// the runs of the plan and the history, an event has no target; a run is drawn where it observes: at the target
	// of the run the agent gives, which for @orbit is the position of the orbit at the run and differs from run to
	// run for a near Earth object, else at the @target of its task, else it has only its bar
	auto runs = [this, &task_targets](const char *property) {
		QList<SchedulerAltitudeChart::Run> runs;
		for (const QStringList& row : m_rows.value(property)) {
			if (is_event(row)) continue;
			SchedulerAltitudeChart::Run run;
			run.name = row[R_NAME];
			run.start = iso_time(row[R_START]);
			run.end = iso_time(row[R_END]);
			run.state = row_light(row);
			if (parse_target(row[R_TARGET], &run.ra, &run.dec)) {
				run.hasTarget = run.ownTarget = true;
			} else {
				run.hasTarget = parse_target(task_targets.value(run.name), &run.ra, &run.dec);
			}
			if (run.start > 0 && run.end > 0) runs.append(run);
		}
		return runs;
	};
	QList<SchedulerAltitudeChart::Run> plan_runs = runs(P_PLAN);
	QList<SchedulerAltitudeChart::Run> history_runs = runs(P_HISTORY);
	m_chart->setRuns(plan_runs);
	m_chart->setHistoryRuns(history_runs);

	// only the targets of the tasks of tonight: with a run in the night plan or a finished run in the night of the chart
	QSet<QString> tonight;
	for (const SchedulerAltitudeChart::Run& run : plan_runs) {
		tonight.insert(run.name);
	}
	if (m_chart->siteKnown()) {
		qint64 night_start = SchedulerSky::nightWindow(QDateTime::currentSecsSinceEpoch(), m_chart->latitude(), m_chart->longitude()).first;
		for (const SchedulerAltitudeChart::Run& run : history_runs) {
			if (run.end >= night_start) tonight.insert(run.name);
		}
	}
	QList<SchedulerAltitudeChart::Target> targets;
	for (const QString& name : storedTaskNames()) {
		if (!tonight.contains(name)) continue;
		SchedulerTask task = SchedulerTask::fromText(texts.value(name));
		SchedulerAltitudeChart::Target target;
		target.name = name;
		if (!parse_target(task.value("target"), &target.ra, &target.dec)) continue;
		QString altitude = task.value("altitude");
		altitude.remove(QRegularExpression("[<>=\\s]"));
		bool ok_altitude;
		double min_altitude = altitude.toDouble(&ok_altitude);
		if (ok_altitude) target.minAltitude = min_altitude;
		targets.append(target);
	}
	m_chart->setTargets(targets);
	// the altitude limits of the agent for every target, an older agent has none
	const SchedulerProperty settings = m_properties.value(P_SETTINGS);
	const SchedulerItem *min_altitude = settings.item(AGENT_SCHEDULER_SETTINGS_MIN_ALTITUDE_ITEM_NAME);
	const SchedulerItem *max_altitude = settings.item(AGENT_SCHEDULER_SETTINGS_MAX_ALTITUDE_ITEM_NAME);
	m_chart->setAltitudeLimits(min_altitude ? min_altitude->number : 0, max_altitude ? max_altitude->number : 90);

	// the colors of the tasks are the lights of the task list
	QMap<QString, int> states;
	for (const QStringList& row : m_rows.value(P_TASKS)) {
		states[row[T_NAME]] = task_light(row);
	}
	m_chart->setTaskStates(states);

	// the night bar of the runs of the night plan
	m_plan->setProperty("siteKnown", !m_site.name.isEmpty() && m_site.item(GEOGRAPHIC_COORDINATES_LATITUDE_ITEM_NAME) != nullptr);
	double longitude = m_site.number(GEOGRAPHIC_COORDINATES_LONGITUDE_ITEM_NAME);
	m_plan->setProperty("latitude", m_site.number(GEOGRAPHIC_COORDINATES_LATITUDE_ITEM_NAME));
	// the lists tell tonight from other nights by the longitude of the site
	for (QTreeWidget *list : { m_tasks, m_plan, m_history }) {
		list->setProperty("longitude", longitude > 180 ? longitude - 360 : longitude);
		list->viewport()->update();
	}

	QStringList highlighted;
	// the task selected in the task list or in the night plan, the lists select the same task
	QTreeWidgetItem *selected = m_tasks->currentItem() ? m_tasks->currentItem() : m_plan->currentItem();
	if (selected && !selected->data(0, ROLE_NAME).toString().isEmpty()) highlighted << selected->data(0, ROLE_NAME).toString();
	m_chart->setHighlighted(highlighted);
}

/* a task selected in the task list is selected in the night plan, its first run, and the other way
   round; a list without the task has no selection, the chart shows the task over the others */
void SchedulerWidget::selectionChanged(QTreeWidget *from) {
	if (from->property("rebuilding").toBool() || m_syncing_selection) {
		return;
	}
	QTreeWidget *other = from == m_tasks ? m_plan : m_tasks;
	QString task = from->currentItem() ? from->currentItem()->data(0, ROLE_TASK).toString() : QString();
	QTreeWidgetItem *current = other->currentItem();
	if (!current || current->data(0, ROLE_TASK).toString() != task) {
		QTreeWidgetItem *match = nullptr;
		for (int i = 0; !task.isEmpty() && i < other->topLevelItemCount() && !match; i++) {
			// a task hidden by the filter or in a folded group can not be selected
			QTreeWidgetItem *item = other->topLevelItem(i);
			if (!item->isHidden() && item->data(0, ROLE_TASK).toString() == task) match = item;
		}
		m_syncing_selection = true;
		if (match) {
			other->setCurrentItem(match);
			other->scrollToItem(match);
		} else {
			other->setCurrentItem(nullptr);
			other->clearSelection();
		}
		m_syncing_selection = false;
		// kept by name when the agent redefines the list
		other->setProperty("selectedName", match ? match->data(0, ROLE_KEY) : QVariant());
	}
	updateChart();
}

void SchedulerWidget::resetProgress() {
	m_task_status->setText(scheduler_led_html(SCHEDULER_IDLE) + " Idle");
	setProgress(m_exposure_progress, 1, 0, "Exposure: Idle");
	setProgress(m_batch_progress, 1, 0, "Batch: Idle");
	setProgress(m_sequence_progress, 1, 0, "Task: Idle");
	m_sequence_label->setText("Total exposure: " + hms(0));
}

/* The progress of the task the scheduler runs, as the Sequence tab shows the sequence of Ain.
   The Scripting Agent runs other sequences too: its state is followed from the start of the
   sequence of a task to its end, and the end of the last task is shown until the next one. */
void SchedulerWidget::updateTaskProgress() {
	QString current = m_properties.value(P_CURRENT).text(AGENT_SCHEDULER_CURRENT_CURRENT_ITEM_NAME);
	if (current != m_progress_current) {
		if (!current.isEmpty()) {
			// a new task: the state of the last sequence is not its own until its sequence starts
			m_progress_shown = true;
			m_task_started = false;
			m_task_finished = false;
			m_exposure_running = false;
			m_task_percent = 0;
			resetProgress();
			m_task_status->setText(scheduler_led_html(SCHEDULER_BUSY) + " Starting");
		} else if (!m_task_started) {
			// the task ended before its sequence started
			resetProgress();
		}
		m_progress_current = current;
	}
	if (!m_progress_shown || m_sequence_state.name.isEmpty()) {
		return;
	}
	if (!m_task_started) {
		if (current.isEmpty() || m_sequence_state.state != SCHEDULER_BUSY) {
			return;
		}
		m_task_started = true;
	}
	// the end of the sequence may come after the scheduler is done with the task
	if (m_task_finished || (current.isEmpty() && m_sequence_state.state == SCHEDULER_BUSY)) {
		return;
	}

	double progress = m_sequence_state.number("PROGRESS");
	double total = m_sequence_state.number("PROGRESS_TOTAL");
	int percent = total > 0 ? int(progress / total * 100 + 0.5) : 0;
	/* An agent with AGENT_SCHEDULER_TASK_PROGRESS gives the share of the expected duration
	   of the task that has elapsed, without its pauses, which also moves during a long step.
	   It is Busy while the task runs and Ok with 0 after it, so its last Busy value is kept. */
	auto task_progress = m_properties.find(P_TASK_PROGRESS);
	if (task_progress != m_properties.end()) {
		if (task_progress->state == SCHEDULER_BUSY) {
			m_task_percent = qBound(0, int(task_progress->number(AGENT_SCHEDULER_TASK_PROGRESS_PROGRESS_ITEM_NAME)), 100);
		}
		percent = m_task_percent;
	}
	double exposure = m_sequence_state.number("EXPOSURE");
	double exposure_total = m_sequence_state.number("EXPOSURE_TOTAL");
	switch (m_sequence_state.state) {
		case SCHEDULER_BUSY:
			if (int(m_sequence_state.number("STEP")) == 0 && progress == 0) {
				setProgress(m_exposure_progress, 1, 0, "Exposure: Idle");
				setProgress(m_batch_progress, 1, 0, "Batch: Idle");
			}
			m_task_status->setText(scheduler_led_html(SCHEDULER_BUSY) + " In progress");
			setProgress(m_sequence_progress, 100, percent, "Task: %v% complete");
			m_sequence_label->setText(QString("Total exposure: %1    (%2 remaining)").arg(hms(exposure_total)).arg(hms(exposure_total - exposure)));
			break;
		case SCHEDULER_OK:
			m_task_finished = true;
			m_task_status->setText(scheduler_led_html(SCHEDULER_OK) + " Complete");
			setProgress(m_sequence_progress, 100, 100, "Task: %v% complete");
			m_sequence_label->setText("Total exposure: " + hms(exposure_total));
			break;
		case SCHEDULER_ALERT:
			m_task_finished = true;
			m_task_status->setText(scheduler_led_html(SCHEDULER_ALERT) + " Failed");
			setProgress(m_sequence_progress, 100, percent, "Task: Failed (%v% complete)");
			m_sequence_label->setText("Total exposure: " + hms(exposure_total));
			break;
		default:
			break;
	}
}

/* The exposures of the Imager Agent while the sequence of a task runs */
void SchedulerWidget::updateExposureProgress() {
	if (!m_task_started || m_task_finished || m_imager_process.name.isEmpty()) {
		return;
	}
	const SchedulerItem *exposure = m_imager_process.item(AGENT_IMAGER_START_EXPOSURE_ITEM_NAME);
	int frames_complete = int(m_imager_stats.number(AGENT_IMAGER_STATS_FRAME_ITEM_NAME));
	int frames_total = int(m_imager_stats.number(AGENT_IMAGER_STATS_FRAMES_ITEM_NAME));
	if (m_imager_process.state == SCHEDULER_BUSY) {
		if (!exposure || !exposure->on) {
			return;
		}
		m_exposure_running = true;
		const SchedulerItem *batch_exposure = m_imager_batch.item(AGENT_IMAGER_BATCH_EXPOSURE_ITEM_NAME);
		int exposure_time = batch_exposure ? int(batch_exposure->target) : 1;
		int elapsed = int(m_exposure_elapsed.elapsed(int(m_imager_stats.number(AGENT_IMAGER_STATS_PHASE_ITEM_NAME)), frames_complete,
			exposure_time, m_imager_stats.number(AGENT_IMAGER_STATS_EXPOSURE_ITEM_NAME)));
		setProgress(m_exposure_progress, exposure_time, qBound(0, elapsed, exposure_time), "Exposure: %v of %m seconds elapsed...");
		if (frames_total < 0) {
			setProgress(m_batch_progress, frames_complete, frames_complete - 1, "Batch: exposure %v complete...");
		} else {
			setProgress(m_batch_progress, frames_total, frames_complete - 1, "Batch: exposure %v of %m complete...");
		}
	} else if (m_exposure_running) {
		m_exposure_running = false;
		if (m_imager_process.state == SCHEDULER_OK) {
			setProgress(m_exposure_progress, 100, 100, "Exposure: Complete");
			setProgress(m_batch_progress, 100, 100, "Batch: Complete");
		} else {
			setProgress(m_exposure_progress, 1, 0, "Exposure: Aborted");
			if (frames_total < 0) {
				setProgress(m_batch_progress, frames_complete, frames_complete - 1, "Batch: exposure %v complete");
			} else {
				setProgress(m_batch_progress, frames_total, frames_complete - 1, "Batch: exposure %v of %m complete");
			}
		}
	}
}

// MARK: Views

/* the status above the progress: what runs now and until when, the next run, the rest of the night and the results;
   every row is shown also without an agent, a value that is not known is a dash */
void SchedulerWidget::updateStatus(bool connected) {
	const QString dash = "<span style=\"color: #8c8c8c;\">\u2013</span>";
	const QString dim = "<span style=\"color: #8c8c8c;\">%1</span>";
	const SchedulerProperty state = m_properties.value(P_STATE);
	const SchedulerProperty current = m_properties.value(P_CURRENT);
	QString running = current.text(AGENT_SCHEDULER_CURRENT_CURRENT_ITEM_NAME);
	QString reason = current.text(AGENT_SCHEDULER_CURRENT_REASON_ITEM_NAME);
	QPair<QString, QString> run = current_run(running);
	qint64 now = QDateTime::currentSecsSinceEpoch();

	// now: the running run, its times from the night plan and what is left, or why nothing runs
	QString now_value = dash, now_detail = "&nbsp;";
	int planned = 0, planned_hooks = 0;
	qint64 planned_time = 0;
	QString next_value = dash, next_detail;
	double longitude = m_plan->property("longitude").toDouble();
	for (const QStringList& row : m_rows.value(P_PLAN)) {
		qint64 start = iso_time(row[R_START]), end = iso_time(row[R_END]);
		if (row[R_STATE] == "RUNNING" && start > 0 && end > start) {
			now_detail = QString("%1 \u2013 %2 UTC, ").arg(clock_time(start), clock_time(end)) +
				(end > now ? duration_text(end - now) + " left" : QString("over by %1").arg(duration_text(now - end)));
		} else if (row[R_STATE] == "PLANNED") {
			if (planned == 0) {
				// as the run of now: the name and the number, then the times and when it starts
				next_value = QString("<b>%1</b>").arg(row[R_NAME].toHtmlEscaped());
				if (!row[R_ID].isEmpty()) next_value += " " + dim.arg((row[R_ID].startsWith("#") ? "" : "#") + row[R_ID].toHtmlEscaped());
				if (start > 0) {
					next_detail = (is_tonight(start, longitude) ? QString() : short_date(start) + " ") + clock_time(start);
					if (end > start) next_detail += " \u2013 " + clock_time(end);
					next_detail += " UTC, " + (start > now ? "in " + duration_text(start - now) : QString("now"));
				}
			}
			// the hook runs are counted apart from the runs of the tasks
			if (row[R_KIND] == "hook") planned_hooks++;
			else planned++;
			if (end > start) planned_time += end - start;
		}
	}
	if (connected) {
		if (!running.isEmpty()) {
			now_value = QString("<b>%1</b> ").arg(run.second.toHtmlEscaped()) + dim.arg(run.first.toHtmlEscaped());
		} else {
			// the reason is why nothing runs now, it is stale while the scheduler is stopped
			bool waiting = state.state == SCHEDULER_BUSY && !reason.isEmpty();
			now_value = dim.arg(waiting ? "waiting: " + reason.toHtmlEscaped() : QString("nothing runs"));
		}
	} else {
		next_value = dash;
	}

	// tonight: the planned runs left and the night of the site
	QString tonight = dash, night_text;
	if (connected) {
		QStringList counts;
		if (planned) counts << QString("%1 %2").arg(planned).arg(planned == 1 ? "run" : "runs");
		if (planned_hooks) counts << QString("%1 %2").arg(planned_hooks).arg(planned_hooks == 1 ? "hook" : "hooks");
		tonight = counts.isEmpty() ? QString("no runs planned") : counts.join(", ") + QString(" planned, %1").arg(duration_text(planned_time));
		if (m_plan->property("siteKnown").toBool()) {
			double latitude = m_plan->property("latitude").toDouble();
			QPair<qint64, qint64> window = SchedulerSky::nightWindow(now, latitude, longitude);
			// the sunset and the sunrise in the window of the chart, the Sun's upper limb at the refracted horizon
			qint64 sunset = 0, sunrise = 0;
			for (qint64 t = window.first; t <= window.second; t += 60) {
				if (SchedulerSky::sunAltitude(t, latitude, longitude) < -0.833) {
					if (!sunset) sunset = t;
					sunrise = t;
				}
			}
			if (sunset) night_text = QString("sunset %1, sunrise %2 UTC").arg(clock_time(sunset), clock_time(sunrise + 60));
		}
	}

	int done = int(state.number(AGENT_SCHEDULER_STATE_DONE_ITEM_NAME)), failed = int(state.number(AGENT_SCHEDULER_STATE_FAILED_ITEM_NAME));
	// the total of the agent has the hook tasks too, the tile counts the tasks that are scheduled, as done and failed do
	int total = int(state.number(AGENT_SCHEDULER_STATE_TOTAL_ITEM_NAME));
	for (const QStringList& row : m_rows.value(P_TASKS)) {
		if (row.size() > T_FLAGS && row[T_FLAGS].contains("hook")) total--;
	}
	total = qMax(total, 0);
	int urgent_done = int(state.number(AGENT_SCHEDULER_STATE_URGENT_DONE_ITEM_NAME)), urgent_failed = int(state.number(AGENT_SCHEDULER_STATE_URGENT_FAILED_ITEM_NAME));

	// two lines in each row always, so nothing below moves
	auto two = [](const QString& first, const QString& second) { return first + "<br>" + (second.isEmpty() ? QString("&nbsp;") : second); };
	m_now_label->setText(two(now_value, connected && !running.isEmpty() ? dim.arg(now_detail) : QString()));
	m_next_label->setText(two(next_value, connected ? dim.arg(next_detail) : QString()));
	m_tonight_label->setText(two(tonight, dim.arg(night_text)));
	for (QLabel *label : { m_now_label, m_next_label, m_tonight_label }) label->setEnabled(connected);

	// a failed count above zero is red
	const QList<int> values = { total, done, failed, urgent_done, urgent_failed };
	for (int i = 0; i < m_tile_values.size(); i++) {
		m_tile_values[i]->setText(connected ? QString::number(values[i]) : "\u2013");
		bool bad = connected && (i == 2 || i == 4) && values[i] > 0;
		m_tile_values[i]->setStyleSheet(QString("border: none; background: transparent; padding: 0px;%1").arg(bad ? " color: #e64545;" : ""));
	}
	m_tiles->setEnabled(connected);
}

void SchedulerWidget::updateState() {
	bool connected = !selectedAgent().isEmpty() && m_properties.contains(P_STATE);
	const SchedulerProperty state = m_properties.value(P_STATE);
	const SchedulerProperty current = m_properties.value(P_CURRENT);
	// AGENT_START_PROCESS is Busy while the scheduler runs; AGENT_ABORT_PROCESS is Busy until an aborted scheduler
	// has stopped, and with GRACEFUL_STOP on while a graceful stop is on its way
	const SchedulerProperty start_process = m_properties.value(P_START_PROCESS);
	bool busy = m_properties.contains(P_START_PROCESS) ? start_process.state == SCHEDULER_BUSY : state.state == SCHEDULER_BUSY;
	const SchedulerProperty abort_process = m_properties.value(P_ABORT_PROCESS);
	bool stopping = busy && abort_process.on(AGENT_SCHEDULER_GRACEFUL_STOP_ITEM_NAME);
	// ABORT stops the scheduler, ABORT_TASK only the running task
	bool abort_busy = abort_process.state == SCHEDULER_BUSY && !abort_process.on(AGENT_SCHEDULER_GRACEFUL_STOP_ITEM_NAME);
	bool aborting = abort_busy && !m_aborting_task;
	bool aborting_task = abort_busy && m_aborting_task;
	bool paused = busy && isPaused();

	// STATE of AGENT_SCHEDULER_CURRENT says what the scheduler does; an agent without it is read from its lights
	QString scheduler_state = current.text(AGENT_SCHEDULER_CURRENT_STATE_ITEM_NAME);
	if (scheduler_state.isEmpty() && connected) {
		scheduler_state = !busy ? "IDLE" : stopping ? "STOPPING" : paused ? "PAUSED" : "RUNNING";
	}
	QString text;
	int light = connected ? state.state : SCHEDULER_IDLE;
	if (!connected) {
		text = "No scheduler agent";
	} else if (aborting) {
		text = "Aborting";
	} else if (aborting_task) {
		text = "Aborting the task";
	} else if (scheduler_state == "IDLE") {
		switch (state.state) {
			case SCHEDULER_OK: text = "Stopped"; break;
			case SCHEDULER_ALERT: text = "Stopped, see the log"; break;
			default: text = "Not started"; light = SCHEDULER_IDLE; break;
		}
	} else if (scheduler_state == "STOPPING") {
		// a graceful stop waits for the running task, other stops stop the running sequence
		text = !stopping ? "Stopping" : paused ? "Paused, stopping after the running task" : "Stopping after the running task";
	} else if (scheduler_state == "PAUSED") {
		text = "Paused";
	} else if (scheduler_state == "STARTING") {
		text = "Starting a task";
	} else if (scheduler_state == "RUNNING") {
		text = "Running";
	} else if (scheduler_state == "HOOK") {
		text = "Running a hook";
	} else if (scheduler_state == "UNSAFE_HOLD") {
		text = "Holding, unsafe conditions";
		light = SCHEDULER_ALERT;
	} else if (scheduler_state == "STANDBY") {
		text = "Standby, waiting for a task";
	} else if (scheduler_state == "WAITING") {
		text = "Waiting for a task";
	} else {
		text = scheduler_state.toHtmlEscaped();
	}
	m_state_label->setText(scheduler_led_html(light) + " " + text);

	updateStatus(connected);

	// START during a graceful stop keeps the scheduler running
	m_start_button->setEnabled(connected && (!busy || stopping));
	m_stop_button->setEnabled(connected && busy && !stopping && !aborting);
	m_abort_button->setEnabled(connected && !aborting);
	m_abort_task_button->setEnabled(canAbortTask());
	m_abort_task_button->setVisible(abort_process.item(AGENT_SCHEDULER_ABORT_TASK_ITEM_NAME) != nullptr);
	// the pause is accepted from START to the stop
	m_pause_button->setText(paused ? "Resume" : "Pause");
	m_pause_button->setIcon(QIcon(paused ? ":resource/play.png" : ":resource/pause.png"));
	m_pause_button->setEnabled(connected && busy && !aborting && m_properties.contains(P_PAUSE_PROCESS));

	// the colors of the states as in the other tabs; Stop, Abort task and Abort share AGENT_ABORT_PROCESS, the one
	// under way is busy, and a refused request is shown on Abort
	bool abort_task_busy = connected && abort_process.state == SCHEDULER_BUSY && m_aborting_task;
	set_button_state(m_start_button, connected ? (busy ? SCHEDULER_BUSY : start_process.state) : SCHEDULER_OK);
	set_button_state(m_pause_button, connected && paused ? SCHEDULER_BUSY : SCHEDULER_OK);
	set_button_state(m_stop_button, connected && stopping ? SCHEDULER_BUSY : SCHEDULER_OK);
	set_button_state(m_abort_task_button, abort_task_busy ? SCHEDULER_BUSY : SCHEDULER_OK);
	set_button_state(m_abort_button, !connected ? SCHEDULER_OK : aborting ? SCHEDULER_BUSY : abort_process.state == SCHEDULER_ALERT ? SCHEDULER_ALERT : SCHEDULER_OK);
	setEnabled(true);
	for (int i = 0; i < m_tabs->count(); i++) {
		if (m_tabs->widget(i) != m_tasks_stack) {
			m_tabs->widget(i)->setEnabled(connected);
		}
	}
	for (QWidget *widget : m_tasks_agent_widgets) {
		widget->setEnabled(connected);
	}
}

/* the group of a task when the list is ordered by state: what runs, what comes, what can not run tonight,
   what the project time accounting defers, what is held back, the hook tasks, what is finished; an agent that gives QUEUED or WAITING has them with QUEUED */
static int task_group(const QString& state) {
	static const QMap<QString, int> groups = {
		{ "RUNNING", 0 },
		{ "PLANNED", 1 }, { "RETRY", 1 }, { "REPEAT", 1 },
		{ "QUEUED", 2 }, { "WAITING", 2 },
		{ "UNPLANNED", 3 },
		{ "DEFERRED", 4 },
		{ "DISABLED", 5 }, { "ERROR", 5 }, { "UNREACHABLE", 5 },
		{ "HOOK", 6 },
		{ "DONE", 7 }, { "FAILED", 7 }, { "EXPIRED", 7 }, { "ABORTED", 7 } };
	return groups.value(state, 2);
}

/* the name of the group of a task when the list is ordered by state */
static QString task_group_name(const QStringList& row) {
	// the running task heads the planned ones in one group, as what goes on tonight
	static const QStringList names = { "Running & planned", "Running & planned", "Queued", "Unplanned", "Deferred by accounting", "Held back", "Hooks", "Finished" };
	return names.value(task_group(row.value(T_STATE)));
}

/* the rows by group, in a group by the planned start, the ones without a start after those, then by task ID */
static QList<QStringList> tasks_by_state(QList<QStringList> rows) {
	std::stable_sort(rows.begin(), rows.end(), [](const QStringList& a, const QStringList& b) {
		int group_a = task_group(a.value(T_STATE)), group_b = task_group(b.value(T_STATE));
		if (group_a != group_b) return group_a < group_b;
		// ISO 8601 times in UTC sort as text
		QString next_a = a.value(T_NEXT), next_b = b.value(T_NEXT);
		if (next_a.isEmpty() != next_b.isEmpty()) return next_b.isEmpty();
		if (next_a != next_b) return next_a < next_b;
		return a.value(T_ID).mid(1).toInt() < b.value(T_ID).mid(1).toInt();
	});
	return rows;
}

/* the group of a task when the list is ordered by target type; a hook or a task that only takes calibration frames has none */
static int target_group(const QStringList& row) {
	QString type = row.value(T_TARGET_TYPE);
	return type == "radec" ? 0 : type == "orbit" ? 1 : type.isEmpty() ? 2 : 3;
}

/* the name of the group of a task when the list is ordered by target type, a type of a later agent is with the others */
static QString target_group_name(const QStringList& row) {
	static const QStringList names = { "Coordinates", "Orbital elements", "No coordinates", "Other" };
	return names.value(target_group(row));
}

/* the one group of the tasks of an older agent, which does not give the target type */
static QString target_unknown_name(const QStringList&) {
	return "Unknown target type";
}

/* the rows by target type, in a group in the order by state */
static QList<QStringList> tasks_by_target(const QList<QStringList>& rows) {
	QList<QStringList> sorted = tasks_by_state(rows);
	std::stable_sort(sorted.begin(), sorted.end(), [](const QStringList& a, const QStringList& b) {
		return target_group(a) < target_group(b);
	});
	return sorted;
}

/* the group of a task when the list is ordered by priority, the class the scheduler takes first is the first one;
   PRIORITY is like "normal 50", "urgent", "hook" or "hook night end" */
static int priority_group(const QStringList& row) {
	static const QStringList classes = { "urgent", "high", "normal", "low", "hook" };
	int group = classes.indexOf(row.value(T_PRIORITY).section(' ', 0, 0));
	return group < 0 ? classes.size() : group;
}

/* the name of the group of a task when the list is ordered by priority, a class of a later agent is with the others */
static QString priority_group_name(const QStringList& row) {
	static const QStringList names = { "Urgent", "High", "Normal", "Low", "Hooks", "Other" };
	return names.value(priority_group(row));
}

/* the rows by priority class, in a class the higher level first, the ones with the same level in the order by state */
static QList<QStringList> tasks_by_priority(const QList<QStringList>& rows) {
	QList<QStringList> sorted = tasks_by_state(rows);
	std::stable_sort(sorted.begin(), sorted.end(), [](const QStringList& a, const QStringList& b) {
		int group_a = priority_group(a), group_b = priority_group(b);
		if (group_a != group_b) return group_a < group_b;
		// urgent and hook tasks have no level
		return a.value(T_PRIORITY).section(' ', 1, 1).toInt() > b.value(T_PRIORITY).section(' ', 1, 1).toInt();
	});
	return sorted;
}

/* the name of the group of a task when the list is ordered by project, the project itself */
static QString project_group_name(const QStringList& row) {
	return row.value(T_PROJECT).isEmpty() ? QString("No project") : row.value(T_PROJECT).toUpper();
}

/* the rows by project, the ones without a project last, in a project in the order by state */
static QList<QStringList> tasks_by_project(const QList<QStringList>& rows) {
	QList<QStringList> sorted = tasks_by_state(rows);
	std::stable_sort(sorted.begin(), sorted.end(), [](const QStringList& a, const QStringList& b) {
		const QString& project_a = a[T_PROJECT];
		const QString& project_b = b[T_PROJECT];
		if (project_a.isEmpty() != project_b.isEmpty()) return project_b.isEmpty();
		return project_a.compare(project_b, Qt::CaseInsensitive) < 0;
	});
	return sorted;
}

void SchedulerWidget::setTasksOrder(int order) {
	m_tasks_order_by = order == ORDER_BY_ID || order == ORDER_BY_TARGET || order == ORDER_BY_PRIORITY || order == ORDER_BY_PROJECT ? order : int(ORDER_BY_STATE);
	showTasksOrder();
	if (m_tasks) updateTasks();
}

/* the order in use is shown; the projects of the tasks are known only while the accounting is on, until then a
   saved order by project is the one by state */
void SchedulerWidget::showTasksOrder() {
	if (!m_tasks_order) return;
	const bool projects = m_accounting && m_accounting->isEnabled();
	int at = m_tasks_order->findData(ORDER_BY_PROJECT);
	if (projects && at < 0) m_tasks_order->addItem("Project", ORDER_BY_PROJECT);
	else if (!projects && at >= 0) m_tasks_order->removeItem(at);
	m_tasks_order->setCurrentIndex(m_tasks_order->findData(m_tasks_order_by == ORDER_BY_PROJECT && !projects ? int(ORDER_BY_STATE) : m_tasks_order_by));
}

void SchedulerWidget::updateTasks() {
	const QList<QStringList> rows = m_rows.value(P_TASKS);
	const bool projects = m_accounting->isEnabled();
	if (projects && m_tasks_order_by == ORDER_BY_PROJECT) {
		fillList(m_tasks, tasks_by_project(rows), T_ID, T_NAME, task_light, project_group_name);
	} else if (m_tasks_order_by == ORDER_BY_STATE || m_tasks_order_by == ORDER_BY_PROJECT) {
		fillList(m_tasks, tasks_by_state(rows), T_ID, T_NAME, task_light, task_group_name);
	} else if (m_tasks_order_by == ORDER_BY_PRIORITY) {
		fillList(m_tasks, tasks_by_priority(rows), T_ID, T_NAME, task_light, priority_group_name);
	} else if (m_tasks_order_by == ORDER_BY_TARGET) {
		bool known = m_properties.value(P_TASKS).text(AGENT_SCHEDULER_TASKS_HEADER_ITEM_NAME).contains(task_columns[T_TARGET_TYPE]);
		fillList(m_tasks, tasks_by_target(rows), T_ID, T_NAME, task_light, known ? target_group_name : target_unknown_name);
	} else {
		fillList(m_tasks, rows, T_ID, T_NAME, task_light);
	}
	filterTasks();
	updateTaskTimes();
	updateHookChoices();
	// the tasks an adjustment can bring back
	QHash<QString, int> exhausted;
	for (const QStringList& row : rows) {
		if (row[T_STATE] == "DEFERRED" && row[T_FLAGS].contains("hours exhausted")) exhausted[SchedulerAccounting::key(row[T_PROJECT])]++;
	}
	m_accounting->setExhaustedTasks(exhausted);
}

/* hides the tasks that do not pass the filter and the headers of the groups without a match; the matches in
   folded groups are shown, else they would not be found. A selected task that gets hidden is no longer selected. */
void SchedulerWidget::filterTasks() {
	QString filter = m_tasks_filter->text();
	bool filtered = !filter.trimmed().isEmpty();
	// nothing to do for a list that is not filtered and was not
	if (!filtered && !m_tasks->property("filtered").toBool()) return;
	m_tasks->setProperty("filtered", filtered);
	const QStringList folded = m_tasks->property("foldedGroups").toStringList();
	const bool by_project = filter.trimmed().startsWith('@'), exact_project = by_project && isWholeProject(filter, m_tasks, T_PROJECT);
	QTreeWidgetItem *header = nullptr;
	bool fold = false;
	int shown = 0, total = 0;
	auto end_group = [&]() {
		if (!header) return;
		QString count = filtered ? QString("%1 of %2").arg(shown).arg(total) : QString::number(total);
		header->setText(0, QString("%1 (%2)").arg(header->data(0, ROLE_KEY).toString(), count));
		header->setHidden(filtered && shown == 0);
	};
	for (int i = 0; i < m_tasks->topLevelItemCount(); i++) {
		QTreeWidgetItem *item = m_tasks->topLevelItem(i);
		if (item->data(0, ROLE_HEADER).toBool()) {
			end_group();
			header = item;
			shown = total = 0;
			fold = !filtered && folded.contains(item->data(0, ROLE_KEY).toString());
			item->setData(0, ROLE_FOLDED, fold);
			continue;
		}
		bool match = by_project ? scheduler_project_matches(filter, exact_project, item->text(T_PROJECT)) : scheduler_task_matches(filter, item->text(T_ID), item->text(T_NAME));
		total++;
		if (match) shown++;
		bool hide = fold || !match;
		if (hide && item == m_tasks->currentItem()) {
			m_tasks->setCurrentItem(nullptr);
			m_tasks->clearSelection();
		}
		item->setHidden(hide);
	}
	end_group();
}

/* the run each task card shows in its time column: its running or first planned run of the night plan,
   for a finished task its last run of the history, else the next start the task list has */
void SchedulerWidget::updateTaskTimes() {
	if (!m_tasks) return;
	QMap<QString, QPair<qint64, qint64>> planned, ran;
	QSet<QString> running;
	for (const QStringList& row : m_rows.value(P_PLAN)) {
		QString task = task_of(row[R_ID]);
		qint64 start = iso_time(row[R_START]);
		if (task.isEmpty() || start == 0 || running.contains(task)) continue;
		if (row[R_STATE] == "RUNNING") running.insert(task);
		if (row[R_STATE] == "RUNNING" || !planned.contains(task) || start < planned[task].first) planned[task] = qMakePair(start, iso_time(row[R_END]));
	}
	for (const QStringList& row : m_rows.value(P_HISTORY)) {
		QString task = task_of(row[R_ID]);
		qint64 start = iso_time(row[R_START]);
		if (!task.isEmpty() && start > 0) ran[task] = qMakePair(start, iso_time(row[R_END]));
	}
	static const QSet<QString> finished = { "DONE", "FAILED", "EXPIRED", "ABORTED" };
	for (int i = 0; i < m_tasks->topLevelItemCount(); i++) {
		QTreeWidgetItem *item = m_tasks->topLevelItem(i);
		if (item->data(0, ROLE_HEADER).toBool()) continue;
		QString task = item->data(0, ROLE_KEY).toString();
		QPair<qint64, qint64> when = planned.value(task);
		if (when.first == 0 && finished.contains(item->text(T_STATE))) when = ran.value(task);
		if (when.first == 0) when = qMakePair(iso_time(item->text(T_NEXT)), qint64(0));
		item->setData(0, ROLE_START, when.first);
		item->setData(0, ROLE_END, when.second);
	}
}

void SchedulerWidget::updateHookChoices() {
	// the hook choices are the stored task names; a box shows the hook of the agent again, so a renamed
	// task shows its new name, only the text being typed in is kept
	QStringList names = storedTaskNames();
	const SchedulerProperty hooks = m_properties.value(P_HOOKS);
	for (auto it = m_hooks.begin(); it != m_hooks.end(); ++it) {
		QComboBox *box = it.value();
		QString text = box->lineEdit()->hasFocus() ? box->currentText() : hookDisplay(hooks.text(it.key()));
		box->blockSignals(true);
		box->clear();
		box->addItem("");
		box->addItems(names);
		box->setCurrentText(text);
		box->blockSignals(false);
	}
}

void SchedulerWidget::updatePlan() {
	fillList(m_plan, m_rows.value(P_PLAN), R_ID, R_NAME, row_light);
	updateTaskTimes();
}

void SchedulerWidget::updateHistory() {
	// oldest first as the agent has it; the list follows its end like a log, unless it was scrolled up
	QScrollBar *bar = m_history->verticalScrollBar();
	bool at_end = m_history->topLevelItemCount() == 0 || bar->value() == bar->maximum();
	fillList(m_history, m_rows.value(P_HISTORY), R_ID, R_NAME, row_light);
	filterHistory();
	updateTaskTimes();
	if (at_end) m_history->scrollToBottom();
}

/* the agent empties its history and the file of it and keeps no copy, so No is the default answer */
void SchedulerWidget::clearHistory() {
	QString agent = selectedAgent();
	if (agent.isEmpty()) return;
	QString question = QString("Clear the history of '%1'?\n\nAll its entries are deleted permanently and the one-off task counters are reset. The tasks are not changed.").arg(agent);
	if (QMessageBox::question(this, "Clear history", question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
		send({ SchedulerRequest::switches1(agent, P_CLEAR_HISTORY, AGENT_SCHEDULER_CLEAR_HISTORY_CLEAR_ITEM_NAME) });
	}
}

/* "@P1" is the project P1 when there is one, in the accounting or in the list, else the start of the project */
bool SchedulerWidget::isWholeProject(const QString& filter, QTreeWidget *list, int column) const {
	const QString project = filter.trimmed().mid(1);
	if (m_accounting->project(project)) return true;
	for (int i = 0; i < list->topLevelItemCount(); i++) {
		if (!project.isEmpty() && list->topLevelItem(i)->text(column).compare(project, Qt::CaseInsensitive) == 0) return true;
	}
	return false;
}

/* hides the rows of the history that do not pass the filter; a selected run hidden by it is no longer selected */
void SchedulerWidget::filterHistory() {
	QString filter = m_history_filter ? m_history_filter->text() : QString();
	const bool by_project = filter.trimmed().startsWith('@'), exact_project = by_project && isWholeProject(filter, m_history, R_PROJECT);
	for (int i = 0; i < m_history->topLevelItemCount(); i++) {
		QTreeWidgetItem *item = m_history->topLevelItem(i);
		bool hide = by_project ? !scheduler_project_matches(filter, exact_project, item->text(R_PROJECT)) :
			!scheduler_history_matches(filter, item->text(R_ID), row_title(item->text(R_KIND), item->text(R_NAME)));
		if (hide && item == m_history->currentItem()) {
			m_history->setCurrentItem(nullptr);
			m_history->clearSelection();
		}
		item->setHidden(hide);
	}
}

void SchedulerWidget::updateSettings() {
	// a field being typed in keeps its text until it is finished
	setComboItems(m_night, m_properties.value(P_NIGHT));

	// an agent without strategies is always compact
	const SchedulerProperty strategy = m_properties.value(P_STRATEGY);
	bool has_strategy = !strategy.items.isEmpty() || m_properties.value(P_SETTINGS).items.isEmpty();
	m_strategy->setVisible(has_strategy);
	m_strategy_label->setVisible(has_strategy);
	setComboItems(m_strategy, strategy);

	// an agent without safety information never holds
	const SchedulerProperty safety_missing = m_properties.value(P_SAFETY_MISSING);
	bool has_safety = !safety_missing.items.isEmpty() || m_properties.value(P_SETTINGS).items.isEmpty();
	m_safety_missing->setVisible(has_safety);
	m_safety_missing_label->setVisible(has_safety);
	m_safety_title->setVisible(has_safety);
	setComboItems(m_safety_missing, safety_missing);

	const SchedulerProperty hooks = m_properties.value(P_HOOKS);
	for (auto it = m_hooks.begin(); it != m_hooks.end(); ++it) {
		bool shown = hasHook(hooks, it.key().toUtf8().constData());
		it.value()->setVisible(shown);
		m_hook_labels[it.key()]->setVisible(shown);
		if (!it.value()->lineEdit()->hasFocus()) it.value()->setCurrentText(hookDisplay(hooks.text(it.key())));
	}

	const SchedulerProperty data = m_properties.value(P_DATA);
	for (auto it = m_data.begin(); it != m_data.end(); ++it) {
		it.value()->setChecked(data.on(it.key()));
	}
	if (!m_data_dir->hasFocus()) m_data_dir->setText(m_properties.value(P_DATA_DIR).text(AGENT_SCHEDULER_DATA_DIR_BASE_ITEM_NAME));

	updateDurations();

	const SchedulerProperty settings = m_properties.value(P_SETTINGS);
	// the items this version does not know, under "Other"
	QStringList other;
	for (const SchedulerItem& item : settings.items) {
		if (!m_settings.contains(item.name) || m_other_settings.contains(item.name)) other.append(item.name);
	}
	if (other != m_other_settings) {
		for (const QString& name : m_other_settings) {
			delete m_settings.take(name);
			delete m_setting_labels.take(name);
		}
		m_other_settings = other;
		int row = 0;
		for (const QString& name : other) {
			const SchedulerItem *item = settings.item(name);
			QLabel *label = new QLabel(item->label + ":");
			m_other_layout->addWidget(label, row, 0, 1, 2);
			QDoubleSpinBox *spin = new QDoubleSpinBox();
			spin->setObjectName("SchedulerSetting_" + name);
			spin->setToolTip(name);
			spin->setKeyboardTracking(false);
			connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &SchedulerWidget::sendSettings);
			m_other_layout->addWidget(spin, row++, 2, 1, 2);
			m_settings[name] = spin;
			m_setting_labels[name] = label;
		}
		m_other_title->setVisible(!other.isEmpty());
	}
	m_conditions_title->setVisible(settings.items.isEmpty() || settings.item(AGENT_SCHEDULER_SETTINGS_CONDITIONS_HOLD_ITEM_NAME) != nullptr || settings.item(AGENT_SCHEDULER_SETTINGS_CONDITIONS_STALE_ITEM_NAME) != nullptr);
	// the ranges come from the agent, an item an older agent does not have is hidden
	for (auto it = m_settings.begin(); it != m_settings.end(); ++it) {
		const SchedulerItem *item = settings.item(it.key());
		QDoubleSpinBox *spin = it.value();
		bool shown = item != nullptr || settings.items.isEmpty();
		spin->setVisible(shown);
		m_setting_labels[it.key()]->setVisible(shown);
		// the label of the item as the agent names it
		if (item != nullptr) m_setting_labels[it.key()]->setText(item->label + ":");
		spin->setEnabled(item != nullptr);
		if (item == nullptr || spin->hasFocus()) continue;
		spin->blockSignals(true);
		spin->setDecimals(item->step > 0 && item->step < 1 ? 1 : 0);
		spin->setRange(item->min, item->max);
		spin->setSingleStep(item->step > 0 ? item->step : 1);
		spin->setValue(item->number);
		spin->blockSignals(false);
	}
}

/* The estimate durations and overheads of AGENT_SCHEDULER_OPERATION_DURATIONS, in the order
   and with the labels of the agent */
void SchedulerWidget::updateDurations() {
	const SchedulerProperty durations = m_properties.value(P_DURATIONS);
	QStringList names;
	for (const SchedulerItem& item : durations.items) {
		names.append(item.name);
	}
	if (names != m_duration_names) {
		qDeleteAll(m_durations);
		qDeleteAll(m_duration_labels);
		m_durations.clear();
		m_duration_labels.clear();
		m_duration_names = names;
		int row = 0;
		for (const SchedulerItem& item : durations.items) {
			QLabel *label = new QLabel(item.label + ":");
			label->setObjectName("SchedulerDurationLabel_" + item.name);
			label->setToolTip(durationTip(item.name));
			m_durations_layout->addWidget(label, row, 0, 1, 2);
			QDoubleSpinBox *spin = new QDoubleSpinBox();
			spin->setObjectName("SchedulerDuration_" + item.name);
			spin->setToolTip(label->toolTip());
			spin->setKeyboardTracking(false);
			connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &SchedulerWidget::sendDurations);
			m_durations_layout->addWidget(spin, row++, 2, 1, 2);
			m_durations[item.name] = spin;
			m_duration_labels[item.name] = label;
		}
	}
	m_durations_title->setVisible(!names.isEmpty());
	for (const SchedulerItem& item : durations.items) {
		QDoubleSpinBox *spin = m_durations[item.name];
		m_duration_labels[item.name]->setText(item.label + ":");
		if (spin->hasFocus()) continue;
		spin->blockSignals(true);
		spin->setDecimals(item.step > 0 && item.step < 1 ? 1 : 0);
		spin->setRange(item.min, item.max);
		spin->setSingleStep(item.step > 0 ? item.step : 1);
		spin->setValue(item.number);
		spin->blockSignals(false);
	}
}

void SchedulerWidget::updateEditorRunning() {
	m_editor->setRunningTask(runningTask());
}

// MARK: Tasks

QStringList SchedulerWidget::storedTaskNames() const {
	QStringList names;
	for (const SchedulerProperty& property : m_properties) {
		if (isTaskProperty(property.name)) {
			names.append(property.label);
		}
	}
	names.sort(Qt::CaseInsensitive);
	return names;
}

QMap<QString, QString> SchedulerWidget::storedTaskTexts() const {
	QMap<QString, QString> texts;
	for (const SchedulerProperty& property : m_properties) {
		if (isTaskProperty(property.name)) {
			texts[property.label] = property.text(AGENT_SCHEDULER_TASK_TASK_ITEM_NAME);
		}
	}
	return texts;
}

QString SchedulerWidget::taskProperty(const QString& taskName) const {
	for (const SchedulerProperty& property : m_properties) {
		if (isTaskProperty(property.name) && property.label.compare(taskName, Qt::CaseInsensitive) == 0) {
			return property.name;
		}
	}
	return QString();
}

QString SchedulerWidget::taskText(const QString& taskName) const {
	QString property = taskProperty(taskName);
	return property.isEmpty() ? QString() : m_properties.value(property).text(AGENT_SCHEDULER_TASK_TASK_ITEM_NAME);
}

/* AGENT_SCHEDULER_TASK_12 for "#12", empty when there is no such task */
QString SchedulerWidget::taskPropertyById(const QString& id) const {
	bool ok;
	int number = id.mid(1).toInt(&ok);
	QString property = ok ? QString::asprintf(AGENT_SCHEDULER_TASK_PROPERTY_NAME, number) : QString();
	return id.startsWith('#') && ok && m_properties.contains(property) ? property : QString();
}

/* "#12" for the stored task with the name, empty for none */
QString SchedulerWidget::taskId(const QString& taskName) const {
	QString property = taskProperty(taskName);
	return property.isEmpty() ? QString() : "#" + property.mid(taskPrefix().size());
}

/* a hook names a task by its ID, so that a rename keeps it, or by its name: shown by the name */
QString SchedulerWidget::hookDisplay(const QString& value) const {
	QString property = taskPropertyById(value.trimmed());
	return property.isEmpty() ? value : m_properties.value(property).label;
}

QString SchedulerWidget::hookValue(const QString& text) const {
	QString id = taskId(text.trimmed());
	return id.isEmpty() ? text.trimmed() : id;
}

QString SchedulerWidget::selectedTask() const {
	QTreeWidgetItem *item = m_tasks->currentItem();
	return item ? item->data(0, ROLE_TASK).toString() : m_tasks->property("selectedName").toString();
}

void SchedulerWidget::onTaskActivated(QTreeWidgetItem *item, int column) {
	Q_UNUSED(column);
	if (item->data(0, ROLE_HEADER).toBool()) {
		return;
	}
	editTask(item->data(0, ROLE_TASK).toString(), item->data(0, ROLE_NAME).toString());
}

void SchedulerWidget::editTask(const QString& id, const QString& name, bool urgent) {
	if (id.isEmpty()) {
		return;
	}
	QString property = taskPropertyById(id);
	if (property.isEmpty()) {
		if (urgent) {
			QMessageBox::information(this, "Edit task", QString("'%1' is a one-off task, it is not stored and can not be edited.").arg(name));
		} else {
			QMessageBox::information(this, "Edit task", QString("There is no task %1 '%2' any more, it was deleted after this run.").arg(id, name));
		}
		return;
	}
	QString label = m_properties.value(property).label;
	if (m_editor->serverName() == label && !m_editor->isModified()) {
		showEditor();
		return;
	}
	if (!m_editor->confirmDiscard()) {
		return;
	}
	showEditor();
	m_editor->loadTask(m_properties.value(property).text(AGENT_SCHEDULER_TASK_TASK_ITEM_NAME), label);
	updateEditorRunning();
	handleScripting(SchedulerProperty());
}

void SchedulerWidget::duplicateTask(const QString& id) {
	QString property = id.isEmpty() ? QString() : taskPropertyById(id);
	if (property.isEmpty() || !m_editor->confirmDiscard()) {
		return;
	}
	showEditor();
	m_editor->loadCopy(m_properties.value(property).text(AGENT_SCHEDULER_TASK_TASK_ITEM_NAME));
	updateEditorRunning();
	handleScripting(SchedulerProperty());
}

void SchedulerWidget::showEditor() {
	QWidget *from = m_tabs->currentWidget();
	if (from != m_tasks_stack || m_tasks_stack->currentWidget() != m_editor) {
		m_editor_origin = from;
	}
	QString origin = m_tabs->tabText(m_tabs->indexOf(m_editor_origin ? m_editor_origin : m_tasks_stack));
	m_editor_back->setText(" " + origin);
	m_editor_back->setToolTip(QString("Back to %1, the editor keeps the task").arg(origin));
	m_tasks_stack->setCurrentWidget(m_editor);
	m_tabs->setCurrentWidget(m_tasks_stack);
	m_unsaved_bar->setVisible(false);
}

void SchedulerWidget::showTaskList() {
	m_tasks_stack->setCurrentWidget(m_tasks_list);
	if (m_editor_origin && m_editor_origin != m_tasks_stack) {
		m_tabs->setCurrentWidget(m_editor_origin);
	}
	m_editor_origin = nullptr;
	updateUnsavedBar();
}

void SchedulerWidget::updateUnsavedBar() {
	// one bar, at the top of the task list, the night plan or the history, whichever is shown
	QWidget *page = m_tabs->currentWidget() == m_tasks_stack ? m_tasks_list : m_tabs->currentWidget();
	bool listed = page == m_tasks_list || page == m_plan_page || page == m_history_page;
	QBoxLayout *layout = listed ? qobject_cast<QBoxLayout *>(page->layout()) : nullptr;
	if (layout && m_unsaved_bar->parentWidget() != page) {
		layout->insertWidget(0, m_unsaved_bar);
	}
	// not over the editor itself; another tab has it also while the editor is open in the Tasks tab
	bool editor_shown = m_tabs->currentWidget() == m_tasks_stack && m_tasks_stack->currentWidget() == m_editor;
	bool unsaved = layout && !editor_shown && m_editor->isModified();
	if (unsaved) {
		QString name = SchedulerTask::fromText(m_editor->taskText()).name().trimmed();
		if (name.isEmpty()) name = m_editor->serverName();
		m_unsaved_label->setText(name.isEmpty() ? QString("New task is not submitted") :
			QString("Task <b>%1</b> is changed but not submitted").arg(name.toHtmlEscaped()));
	}
	m_unsaved_bar->setVisible(unsaved);
}

void SchedulerWidget::discardEditorChanges() {
	if (!m_editor->confirmDiscard()) {
		return;
	}
	// a stored task is shown again as the scheduler has it, a task never submitted is dropped
	QString property = m_editor->serverName().isEmpty() ? QString() : taskProperty(m_editor->serverName());
	if (property.isEmpty()) {
		m_editor->newTask();
	} else {
		m_editor->loadTask(m_properties.value(property).text(AGENT_SCHEDULER_TASK_TASK_ITEM_NAME), m_properties.value(property).label);
	}
	updateUnsavedBar();
}

void SchedulerWidget::resetTask(const QString& id) {
	if (id.isEmpty()) {
		return;
	}
	// the command and the task in one request, see SCHEDULER.md
	send({ SchedulerRequest::text(selectedAgent(), P_RESET_TASK, AGENT_SCHEDULER_RESET_TASK_NAME_ITEM_NAME, id) });
}

void SchedulerWidget::deleteTask(const QString& id) {
	if (id.isEmpty()) {
		return;
	}
	QString property = taskPropertyById(id);
	QString name = property.isEmpty() ? id : m_properties.value(property).label;
	QString question = QString("Delete the task '%1'?").arg(name);
	if (task_of(current_run(m_properties.value(P_CURRENT).text(AGENT_SCHEDULER_CURRENT_CURRENT_ITEM_NAME)).first) == id) {
		question += "\n\nThe task is running, it will be aborted.";
	}
	if (QMessageBox::question(this, "Delete task", question) != QMessageBox::Yes) {
		return;
	}
	send({ SchedulerRequest::text(selectedAgent(), P_DELETE_TASK, AGENT_SCHEDULER_DELETE_TASK_NAME_ITEM_NAME, id) });
}

/* ABORT_TASK while a task, not a hook, runs or is paused; the agent refuses it otherwise and says why */
bool SchedulerWidget::canAbortTask() const {
	if (selectedAgent().isEmpty() || !m_properties.contains(P_STATE)) return false;
	const SchedulerProperty abort = m_properties.value(P_ABORT_PROCESS);
	if (!abort.item(AGENT_SCHEDULER_ABORT_TASK_ITEM_NAME)) return false;
	// the task can be aborted once during a graceful stop, which keeps the property Busy
	if (abort.state == SCHEDULER_BUSY && (m_aborting_task || !abort.on(AGENT_SCHEDULER_GRACEFUL_STOP_ITEM_NAME))) return false;
	const SchedulerProperty current = m_properties.value(P_CURRENT);
	if (current.text(AGENT_SCHEDULER_CURRENT_CURRENT_ITEM_NAME).isEmpty()) return false;
	QString state = current.text(AGENT_SCHEDULER_CURRENT_STATE_ITEM_NAME);
	if (state == "STOPPING" && abort.on(AGENT_SCHEDULER_GRACEFUL_STOP_ITEM_NAME)) {
		// a graceful stop waits for the running task or runs the shutdown hook, a hook is not a task
		QString id = current_run(current.text(AGENT_SCHEDULER_CURRENT_CURRENT_ITEM_NAME)).first.section('.', 0, 0);
		for (const QStringList& row : m_rows.value(P_TASKS)) {
			if (row[T_ID] == id) return !row[T_FLAGS].contains("hook");
		}
		return false;
	}
	return state.isEmpty() || state == "RUNNING" || state == "PAUSED";
}

void SchedulerWidget::abortTask() {
	QString name = current_run(m_properties.value(P_CURRENT).text(AGENT_SCHEDULER_CURRENT_CURRENT_ITEM_NAME)).second;
	QString question = QString("Abort the running task '%1'?\n\nThe scheduler goes on with the next task. "
		"The task is not run again until you reset or edit it.").arg(name);
	if (QMessageBox::question(this, "Abort task", question) == QMessageBox::Yes) {
		send({ SchedulerRequest::switches1(selectedAgent(), P_ABORT_PROCESS, AGENT_SCHEDULER_ABORT_TASK_ITEM_NAME) });
	}
}

void SchedulerWidget::onTasksContextMenu(const QPoint& pos) {
	QTreeWidgetItem *item = m_tasks->itemAt(pos);
	if (!item || item->data(0, ROLE_HEADER).toBool()) {
		return;
	}
	m_tasks->setCurrentItem(item);
	QString id = item->data(0, ROLE_TASK).toString();
	QString property = taskPropertyById(id);
	bool stored = !property.isEmpty();
	QString name = stored ? m_properties.value(property).label : item->data(0, ROLE_NAME).toString();

	QMenu menu(this);
	menu.addAction("Edit", this, [this, id, name]() { editTask(id, name); })->setEnabled(stored);
	menu.addAction("Duplicate", this, [this, id]() { duplicateTask(id); })->setEnabled(stored);
	menu.addAction("Save to file...", this, [this, name]() { saveTaskToFile(name); })->setEnabled(stored);
	menu.addSeparator();
	menu.addAction("Reset", this, [this, id]() { resetTask(id); });
	bool running = task_of(current_run(m_properties.value(P_CURRENT).text(AGENT_SCHEDULER_CURRENT_CURRENT_ITEM_NAME)).first) == id;
	if (running && m_properties.value(P_ABORT_PROCESS).item(AGENT_SCHEDULER_ABORT_TASK_ITEM_NAME)) {
		menu.addAction("Abort", this, [this]() { abortTask(); })->setEnabled(canAbortTask());
	}
	const QString project = item->text(T_PROJECT);
	if (!project.isEmpty() && m_accounting->isEnabled()) {
		menu.addSeparator();
		if (!m_accounting->project(project)) {
			menu.addAction(QString("Add project %1...").arg(project), this, [this, project]() { showProject(project); });
		} else {
			if (item->text(T_STATE) == "DEFERRED" && m_accounting->currentSemester()) {
				menu.addAction(QString("Give hours to %1...").arg(project), this, [this, project]() {
					showProject(project);
					m_projects_page->giveHours(project);
				});
			}
			menu.addAction(QString("Show project %1").arg(project), this, [this, project]() { showProject(project); });
		}
	}
	menu.addSeparator();
	QMenu *hooks = menu.addMenu("Use as hook");
	hooks->setEnabled(stored);
	const SchedulerProperty hook_property = m_properties.value(P_HOOKS);
	for (const auto& hook : hook_items) {
		if (!hasHook(hook_property, hook[0])) continue;
		QString item_name = hook[0];
		bool is_hook = hookDisplay(hook_property.text(item_name)).compare(name, Qt::CaseInsensitive) == 0;
		QAction *action = hooks->addAction(hook[1], this, [this, id, name, property, item_name, is_hook]() {
			useAsHook(id, name, property, item_name, is_hook);
		});
		action->setCheckable(true);
		action->setChecked(is_hook);
	}
	menu.addSeparator();
	menu.addAction("Delete", this, [this, id]() { deleteTask(id); });
	menu.exec(m_tasks->viewport()->mapToGlobal(pos));
}

void SchedulerWidget::useAsHook(const QString& id, const QString& name, const QString& property, const QString& item_name, bool is_hook) {
	QList<SchedulerRequest> requests;
	SchedulerTask task = SchedulerTask::fromText(m_properties.value(property).text(AGENT_SCHEDULER_TASK_TASK_ITEM_NAME));
	if (!is_hook && task.value("priority").trimmed() != "hook") {
		// @priority hook first, so that a running scheduler does not pick the task as an ordinary one
		QStringList dropped;
		for (const auto& entry : task.header()) {
			if (SchedulerTaskForm::hookRejectedKeys().contains(entry.first)) dropped.append("@" + entry.first);
		}
		QString question = QString("Make '%1' a hook-only task?\n\n"
			"It will run only as a hook, never as an ordinary task.").arg(name);
		if (!dropped.isEmpty()) {
			question += QString("\n\nThese settings do not apply to hooks and will be removed: %1").arg(dropped.join(", "));
		}
		QMessageBox::StandardButton answer = QMessageBox::question(this, "Use as hook", question,
			QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::Yes);
		if (answer == QMessageBox::Cancel) {
			return;
		}
		if (answer == QMessageBox::Yes) {
			QList<QPair<QString, QString>> header;
			bool has_priority = false;
			for (const auto& entry : task.header()) {
				if (SchedulerTaskForm::hookRejectedKeys().contains(entry.first)) continue;
				if (entry.first == "priority") {
					header.append(qMakePair(entry.first, QString("hook")));
					has_priority = true;
				} else {
					header.append(entry);
				}
			}
			if (!has_priority) {
				int at = 0;
				while (at < header.size() && header[at].first != "task") at++;
				header.insert(at < header.size() ? at + 1 : 0, qMakePair(QString("priority"), QString("hook")));
			}
			task.setHeader(header);
			requests.append(SchedulerRequest::text(selectedAgent(), property, AGENT_SCHEDULER_TASK_TASK_ITEM_NAME, task.toText()));
		}
	}
	// by the task ID, a rename keeps the hook
	requests.append(SchedulerRequest::text(selectedAgent(), P_HOOKS, item_name, is_hook ? QString() : id));
	send(requests);
}

static QString fileNameFor(const QString& taskName) {
	QString name = taskName;
	name.replace(QRegularExpression("[^A-Za-z0-9._ +-]"), "_");
	return name.isEmpty() ? QString("untitled") : name;
}

void SchedulerWidget::saveTaskToFile(const QString& name) {
	QString text = taskText(name);
	QString file_name = QFileDialog::getSaveFileName(this, "Save Task", QDir(QDir::homePath()).filePath(fileNameFor(name) + ".task"),
		"Task files (*.task);;All files (*)");
	if (file_name.isEmpty()) {
		return;
	}
	QFile file(file_name);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
		QMessageBox::critical(this, "Save Task", QString("Can not save %1: %2").arg(file_name, file.errorString()));
		return;
	}
	QTextStream(&file) << text;
}

void SchedulerWidget::onExportTasks() {
	QStringList names = storedTaskNames();
	if (names.isEmpty()) {
		QMessageBox::information(this, "Export tasks", "There are no stored tasks.");
		return;
	}
	QString dir = QFileDialog::getExistingDirectory(this, "Export tasks to folder", QDir::homePath());
	if (dir.isEmpty()) {
		return;
	}
	QStringList existing;
	for (const QString& name : names) {
		if (QFileInfo::exists(QDir(dir).filePath(fileNameFor(name) + ".task"))) {
			existing.append(fileNameFor(name) + ".task");
		}
	}
	if (!existing.isEmpty() && QMessageBox::question(this, "Export tasks",
		QString("These files exist and will be replaced:\n\n%1\n\nContinue?").arg(existing.join("\n"))) != QMessageBox::Yes) {
		return;
	}
	QStringList failed;
	for (const QString& name : names) {
		QFile file(QDir(dir).filePath(fileNameFor(name) + ".task"));
		if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
			failed.append(file.fileName());
			continue;
		}
		QTextStream(&file) << taskText(name);
	}
	if (!failed.isEmpty()) {
		QMessageBox::critical(this, "Export tasks", QString("Can not write:\n\n%1").arg(failed.join("\n")));
	}
}

void SchedulerWidget::onImportTasks() {
	QStringList files = QFileDialog::getOpenFileNames(this, "Import tasks", QDir::homePath(), "Task files (*.task *.js);;All files (*)");
	if (files.isEmpty()) {
		return;
	}
	QList<SchedulerRequest> requests;
	for (const QString& file_name : files) {
		QFile file(file_name);
		if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
			QMessageBox::critical(this, "Import tasks", QString("Can not open %1: %2").arg(file_name, file.errorString()));
			return;
		}
		requests.append(SchedulerRequest::text(selectedAgent(), P_ADD_TASK, AGENT_SCHEDULER_ADD_TASK_TASK_ITEM_NAME, QTextStream(&file).readAll()));
	}
	// the scheduler answers every upload with a message in the log
	send(requests);
}

void SchedulerWidget::sendTask(const QString& property, const QString& text) {
	if (selectedAgent().isEmpty()) {
		m_editor->setResult(false, "Task not submitted: no scheduler agent", false);
		updateUnsavedBar();
		return;
	}
	m_pending_property = property;
	m_result_property.clear();
	m_messages.remove(property);
	// the item of AGENT_SCHEDULER_ADD_TASK, AGENT_SCHEDULER_URGENT_TASK and AGENT_SCHEDULER_TASK_<id> alike
	send({ SchedulerRequest::text(selectedAgent(), property, AGENT_SCHEDULER_TASK_TASK_ITEM_NAME, text) });
}

void SchedulerWidget::send(const QList<SchedulerRequest>& requests) {
	if (selectedAgent().isEmpty()) {
		return;
	}
	emit sendRequests(requests);
}
