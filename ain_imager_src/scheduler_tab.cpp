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

// The Scheduler tab: the SchedulerWidget gets copies of the properties of the
// Scheduler Agent and of the Scripting Agent on its server, and its requests
// are sent here.

#include "imagerwindow.h"
#include "indigoclient.h"
#include "propertycache.h"
#include <conf.h>
#include "scheduler/SchedulerOrbitSearch.h"

void write_conf();

static SchedulerProperty scheduler_property(indigo_property *property) {
	SchedulerProperty copy;
	copy.device = QString::fromUtf8(property->device);
	copy.name = QString::fromUtf8(property->name);
	copy.label = QString::fromUtf8(property->label);
	copy.state = property->state;
	copy.items.reserve(property->count);
	for (int i = 0; i < property->count; i++) {
		indigo_item *item = &property->items[i];
		SchedulerItem copy_item;
		copy_item.name = QString::fromUtf8(item->name);
		copy_item.label = QString::fromUtf8(item->label);
		switch (property->type) {
			case INDIGO_TEXT_VECTOR:
				// task texts are longer than INDIGO_VALUE_SIZE
				copy_item.text = QString::fromUtf8(indigo_get_text_item_value(item));
				break;
			case INDIGO_NUMBER_VECTOR:
				copy_item.number = item->number.value;
				copy_item.target = item->number.target;
				copy_item.min = item->number.min;
				copy_item.max = item->number.max;
				copy_item.step = item->number.step;
				break;
			case INDIGO_SWITCH_VECTOR:
				copy_item.on = item->sw.value;
				break;
			case INDIGO_LIGHT_VECTOR:
				copy_item.light = item->light.value;
				break;
			default:
				break;
		}
		copy.items.append(copy_item);
	}
	return copy;
}

void ImagerWindow::create_scheduler_tab(QFrame *scheduler_frame) {
	QVBoxLayout *layout = new QVBoxLayout();
	layout->setAlignment(Qt::AlignTop);
	layout->setContentsMargins(0, 0, 0, 0);
	scheduler_frame->setLayout(layout);
	scheduler_frame->setFrameShape(QFrame::StyledPanel);
	scheduler_frame->setMinimumWidth(TOOLBAR_MIN_WIDTH);
	scheduler_frame->setContentsMargins(0, 0, 0, 0);

	// the element files of the Minor Planet Center the orbit search looks in
	SchedulerOrbitSearch::setFilesConfig(QString("%1/%2").arg(config_path, ORBIT_FILES_FILENAME));
	m_scheduler = new SchedulerWidget();
	m_scheduler->setVisible(false);
	m_scheduler->setTasksByState(conf.scheduler_tasks_by_state);
	layout->addWidget(m_scheduler->controlPanel());

	connect(m_scheduler, &SchedulerWidget::sendRequests, this, &ImagerWindow::on_scheduler_send_requests);
	connect(m_scheduler, &SchedulerWidget::agentSelected, this, &ImagerWindow::on_scheduler_agent_selected);
	connect(m_scheduler, &SchedulerWidget::tasksOrderChanged, this, [](bool by_state) {
		conf.scheduler_tasks_by_state = by_state;
		write_conf();
	});
	connect(m_scheduler, &SchedulerWidget::logMessage, this, [this](const QString& message, bool alert) {
		window_log(message.toUtf8().constData(), alert ? INDIGO_ALERT_STATE : INDIGO_OK_STATE);
	});
}

void ImagerWindow::on_scheduler_agent_selected(const QString& agent) {
	if (agent.isEmpty()) {
		return;
	}
	QtConcurrent::run([=]() {
		indigo_enumerate_properties(nullptr, &INDIGO_ALL_PROPERTIES);
	});
}

/* Few setups run the Scheduler Agent, so the Scheduler tab is shown only while it is loaded on
   a connected server, whoever loaded it. If the agent goes away while its tab is selected, as
   with a lost connection, the tab stays until another one is selected: a task may be edited there.
   Hidden, the tab is also disabled, which turns its shortcut off. */
void ImagerWindow::update_scheduler_tab() {
	bool show = !m_scheduler->selectedAgent().isEmpty() || m_tools_tabbar->currentIndex() == SCHEDULER_TAB;
	if (show == m_tools_tabbar->isTabEnabled(SCHEDULER_TAB)) {
		return;
	}
	m_tools_tabbar->setTabEnabled(SCHEDULER_TAB, show);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
	m_tools_tabbar->setTabVisible(SCHEDULER_TAB, show);
#endif
}

/* like at the connection, by name when the server does not list it: a server started
   with drivers on its command line lists only those */
void ImagerWindow::load_scheduler_agent(const QString &server) const {
	QByteArray device = server.toUtf8();
	indigo_property *p = properties.get(device.constData(), "DRIVERS");
	if (p && !indigo_get_switch(p, "indigo_agent_scheduler")) {
		change_server_driver(server, "indigo_agent_scheduler", true);
	}
}

/* Turned off, the Scheduler Agent is not unloaded: other clients may use it, and an
   unload would abort a running night */
void ImagerWindow::on_scheduler_enabled_changed(bool enabled) {
	conf.scheduler_enabled = enabled;
	write_conf();
	if (enabled) {
		for (const QString &server : m_solver_servers) {
			load_scheduler_agent(server);
		}
	} else if (!m_scheduler->selectedAgent().isEmpty()) {
		window_log("The Scheduler Agent stays loaded, it will not be loaded at the next connection");
	}
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_scheduler_send_requests(const QList<SchedulerRequest>& requests) {
	// one job sends the batch in order, so that a task name precedes its command
	QtConcurrent::run([=]() {
		for (const SchedulerRequest& request : requests) {
			QByteArray device = request.device.toUtf8();
			QByteArray property = request.property.toUtf8();
			QList<QByteArray> item_names;
			for (const QString& item : request.items) {
				item_names.append(item.toUtf8());
			}
			QVector<const char*> items;
			for (const QByteArray& item : item_names) {
				items.append(item.constData());
			}
			indigo_debug("[SCHEDULER] %s.%s (%d items)", device.constData(), property.constData(), int(items.size()));
			switch (request.type) {
				case SchedulerRequest::Text: {
					QList<QByteArray> texts;
					for (const QString& text : request.texts) {
						texts.append(text.toUtf8());
					}
					QVector<const char*> values;
					for (const QByteArray& text : texts) {
						values.append(text.constData());
					}
					indigo_change_text_property(nullptr, device.constData(), property.constData(), items.size(), items.data(), values.data());
					break;
				}
				case SchedulerRequest::Switch: {
					QVector<bool> values;
					for (bool value : request.switches) {
						values.append(value);
					}
					indigo_change_switch_property(nullptr, device.constData(), property.constData(), items.size(), items.data(), values.data());
					break;
				}
				case SchedulerRequest::Number: {
					QVector<double> values;
					for (double value : request.numbers) {
						values.append(value);
					}
					indigo_change_number_property(nullptr, device.constData(), property.constData(), items.size(), items.data(), values.data());
					break;
				}
			}
		}
	});
}

void ImagerWindow::scheduler_property_define(indigo_property *property) {
	m_scheduler->defineProperty(scheduler_property(property));
	update_scheduler_tab();
}

void ImagerWindow::scheduler_property_change(indigo_property *property) {
	m_scheduler->updateProperty(scheduler_property(property));
}

void ImagerWindow::scheduler_property_delete(indigo_property *property) {
	m_scheduler->deleteProperty(QString::fromUtf8(property->device), QString::fromUtf8(property->name));
	update_scheduler_tab();
}
