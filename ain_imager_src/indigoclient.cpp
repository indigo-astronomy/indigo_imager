// Copyright (c) 2019 Rumen G.Bogdanovski & David Hulse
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


#include <QtConcurrent/QtConcurrent>
#include <indigo/indigo_client.h>
#include <indigo/indigo_names.h>
#include "indigoclient.h"
#include "conf.h"
#include <chrono>

bool processed_device(char *device) {
	if (device == nullptr) return false;
	if (
		strncmp(device, "Imager Agent", 12) &&
		strncmp(device, "Guider Agent", 12) &&
		strncmp(device, "Mount Agent", 11) &&
		!is_solver_agent(device) &&
		strncmp(device, "Configuration agent", 19) &&
		strncmp(device, "Configuration Agent", 19) &&
		strncmp(device, "Scripting Agent", 15) &&
		strncmp(device, "Scheduler Agent", 15) &&
		strncmp(device, "Server", 6)
	) {
		return false;
	} else {
		return true;
	}
}

bool client_match_property(indigo_property *property, const char *property_name) {
	if (property == nullptr || property_name == nullptr) return false;

	return (bool)(!strncmp(property->name, property_name, INDIGO_NAME_SIZE));
}

bool client_match_item(indigo_item *item, const char *item_name) {
	if (item == nullptr || item_name == nullptr) return false;

	return (bool)(!strncmp(item->name, item_name, INDIGO_NAME_SIZE));
}

bool client_match_device_property(indigo_property *property, const char *device_name, const char *property_name) {
	if (property_name == nullptr && device_name == nullptr) return false;

	if (property_name == nullptr) {
		return (!strncmp(property->device, device_name, INDIGO_NAME_SIZE));
	}

	if (device_name == nullptr) {
		return (!strncmp(property->name, property_name, INDIGO_NAME_SIZE));
	}

	return (!strncmp(property->name, property_name, INDIGO_NAME_SIZE) && !strncmp(property->device, device_name, INDIGO_NAME_SIZE));
}

bool client_match_device_prefix_property(indigo_property *property, const char *device_name_prefix, const char *property_name) {
	if (property_name == nullptr && device_name_prefix == nullptr) return false;

	if (property_name == nullptr) {
		return (!strncmp(property->device, device_name_prefix, strlen(device_name_prefix)));
	}

	if (device_name_prefix == nullptr) {
		return (!strncmp(property->name, property_name, INDIGO_NAME_SIZE));
	}

	return (!strncmp(property->name, property_name, INDIGO_NAME_SIZE) && !strncmp(property->device, device_name_prefix, strlen(device_name_prefix)));
}


bool client_match_device_no_property(indigo_property *property, const char *device_name) {
	if (device_name == nullptr) return false;

	return (property->name[0] == '\0' && !strncmp(property->device, device_name, INDIGO_NAME_SIZE));
}


static indigo_result client_attach(indigo_client *client) {
	indigo_enumerate_properties(client, &INDIGO_ALL_PROPERTIES);
	return INDIGO_OK;
}

bool IndigoClient::is_exposing(const char* device) {
	QMutexLocker locker(&m_exposing_mutex);
	return m_is_exposing.value(device, false);
}

// Like is_exposing(), but also returns true once for the frame that was
// already in-flight when AGENT_START_PROCESS transitioned to non-BUSY
// (i.e. when AGENT_START_PROCESS OK beats CCD_IMAGE OK to the client).
bool IndigoClient::consume_is_exposing(const char* device) {
	QMutexLocker locker(&m_exposing_mutex);
	const bool was_pending = m_blob_pending.take(device);
	m_frame_pending.remove(device);
	return was_pending || m_is_exposing.value(device, false);
}

void IndigoClient::remove_is_exposing_entry(const char* device) {
	QMutexLocker locker(&m_exposing_mutex);
	m_is_exposing.remove(device);
	m_blob_pending.remove(device);
	m_saved_remotely.remove(device);
	m_frame_pending.remove(device);
}

// A CCD_IMAGE came, downloaded or not: the frame of the exposure is not in flight any more.
void IndigoClient::image_received(const char* device) {
	QMutexLocker locker(&m_exposing_mutex);
	m_frame_pending.remove(device);
	m_blob_pending.remove(device);
}

void IndigoClient::select_imager_agent(const QByteArray &name) {
	QMutexLocker locker(&m_selected_mutex);
	m_selected_imager = name;
}

void IndigoClient::select_guider_agent(const QByteArray &name) {
	QMutexLocker locker(&m_selected_mutex);
	m_selected_guider = name;
}

// Whether another agent is chosen in the tab of this imager or guider agent. Its images are neither
// shown nor saved, see ImagerWindow::on_create_preview(), and their download would take the place of
// the one of the chosen agent: a server connected under two addresses sends each image twice. While no
// agent is chosen, as during a connection, no agent is turned down.
bool IndigoClient::not_selected(const char* device) {
	QMutexLocker locker(&m_selected_mutex);
	const QByteArray &selected = !strncmp(device, "Guider Agent", 12) ? m_selected_guider : m_selected_imager;
	return !selected.isEmpty() && strncmp(selected.constData(), device, INDIGO_NAME_SIZE - 1) != 0;
}

void IndigoClient::forget_upload_mode(const char* device) {
	QMutexLocker locker(&m_exposing_mutex);
	m_saved_remotely.remove(device);
}

// Whether the camera of the imager agent also saves the frames on the server. A sequence of the
// scripting agent, also of a scheduler task, sets the upload mode itself, so Ain's own settings
// do not tell it.
bool IndigoClient::saves_remotely(const char* device) {
	QMutexLocker locker(&m_exposing_mutex);
	return m_saved_remotely.value(device, false);
}

void IndigoClient::update_save_blob(indigo_property *property)	 {
	if (client_match_device_prefix_property(property, "Imager Agent", CCD_UPLOAD_MODE_PROPERTY_NAME)) {
		bool remote = false;
		for (int i = 0; i < property->count; i++) {
			if (
				(client_match_item(&property->items[i], CCD_UPLOAD_MODE_LOCAL_ITEM_NAME) ||
				client_match_item(&property->items[i], CCD_UPLOAD_MODE_BOTH_ITEM_NAME)) &&
				property->items[i].sw.value
			) {
				remote = true;
			}
		}
		QMutexLocker locker(&m_exposing_mutex);
		m_saved_remotely.insert(property->device, remote);
	} else if (client_match_device_prefix_property(property, "Imager Agent", CCD_EXPOSURE_PROPERTY_NAME) && property->state == INDIGO_BUSY_STATE) {
		// a new exposure, a focus frame or a preview after a batch, is not the last frame of the batch;
		// an exposure of a batch has its frame in flight until its CCD_IMAGE comes
		QMutexLocker locker(&m_exposing_mutex);
		m_blob_pending.remove(property->device);
		if (m_is_exposing.value(property->device, false)) {
			m_frame_pending.insert(property->device, true);
		}
	} else if (client_match_device_prefix_property(property, "Imager Agent", AGENT_START_PROCESS_PROPERTY_NAME)) {
		bool is_exposing = false;
		if(property->state != INDIGO_BUSY_STATE) {
			is_exposing = false;
		} else {
			bool sequence_running = false;
			bool batch_running = false;
			for (int i = 0; i < property->count; i++) {
				if(client_match_item(&property->items[i], AGENT_IMAGER_START_EXPOSURE_ITEM_NAME)) {
					batch_running = property->items[i].sw.value;
				}
			}
			is_exposing = sequence_running || batch_running;
		}
		QMutexLocker locker(&m_exposing_mutex);
		// If a batch just ended with the CCD_IMAGE of its last exposure still in flight (it
		// comes after AGENT_START_PROCESS went OK), latch a one-shot flag so that it is still
		// treated as a batch frame. A frame that already came, also one not downloaded with the
		// previews of the server, leaves no latch: a CCD_IMAGE sent again later is not saved.
		if (m_is_exposing.value(property->device, false) && !is_exposing && m_frame_pending.value(property->device, false)) {
			m_blob_pending.insert(property->device, true);
		}
		if (!is_exposing) {
			m_frame_pending.remove(property->device);
		}
		m_is_exposing.insert(property->device, is_exposing);
	}
}


static bool download_blob_async(indigo_property *property, QAtomicInt *downloading, bool save_blob = false, bool saved_remotely = false) {
	const int max_concurrent_downloads = 1;
	IndigoClient &client = IndigoClient::instance();

	int prev = downloading->fetchAndAddRelaxed(1);
	if (prev >= max_concurrent_downloads) {
		downloading->fetchAndAddRelaxed(-1);
		indigo_error("Maximum concurrent downloads (%d) reached, skipping...", max_concurrent_downloads);
		return false;
	}
	if (prev > 0 && prev < max_concurrent_downloads) {
		indigo_log("BLOB: %d Concurrent downloads (limit %d)", prev + 1, max_concurrent_downloads);
	}

	if (downloading == &client.imager_downloading) {
		emit(client.imager_download_started());
	}

	QtConcurrent::run([property, downloading, save_blob, saved_remotely]() {
		IndigoClient &client = IndigoClient::instance();
		for (int row = 0; row < property->count; row++) {
			indigo_item *blob_item = (indigo_item*)malloc(sizeof(indigo_item));
			memcpy(blob_item, &property->items[row], sizeof(indigo_item));
			blob_item->blob.value = nullptr;

			auto t0 = std::chrono::high_resolution_clock::now();
			if (*property->items[row].blob.url && indigo_populate_http_blob_item(blob_item)) {
				auto t1 = std::chrono::high_resolution_clock::now();
				auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
				property->items[row].blob.value = nullptr;
				indigo_log("BLOB: %s.%s (%s, %ld bytes) downloaded in %ld ms", property->device, property->name, blob_item->blob.url, blob_item->blob.size, ms);
				emit(client.create_preview(property, blob_item, save_blob, saved_remotely));
			} else {
				if (blob_item->blob.value) free(blob_item->blob.value);
				free(blob_item);
			}
		}

		int remaining = downloading->fetchAndAddRelaxed(-1) - 1; // fetchAndAddRelaxed returns previous value rhis is why -1

		if (remaining <= 0 && downloading == &client.imager_downloading) {
			emit(client.imager_download_completed());
		}

		if (remaining < 0) {
			// should not happen, but just in case
			*downloading = 0;  // Changed from downloading->store(0)
		}
	});

	return true;
}

static void handle_blob_property(indigo_property *property) {
	IndigoClient &client = IndigoClient::instance();
	static char error_message[] = "Error: Download is not fast enough, skipping frame.";
	if (property->state == INDIGO_OK_STATE && property->perm != INDIGO_WO_PERM) {
		if ((!strncmp(property->device, "Imager Agent", 12) || !strncmp(property->device, "Guider Agent", 12)) && client.not_selected(property->device)) {
			// choosing the agent later asks for its properties, its last image is downloaded then
			if (!strncmp(property->device, "Imager Agent", 12) && !strncmp(property->name, CCD_IMAGE_PROPERTY_NAME, INDIGO_NAME_SIZE)) {
				client.image_received(property->device);
			}
			indigo_debug("BLOB: Skipping %s.%s, another agent is selected", property->device, property->name);
		} else if (!strncmp(property->device, "Imager Agent", 12)) {
			if (!strncmp(property->name, CCD_IMAGE_PROPERTY_NAME, INDIGO_NAME_SIZE) && (conf.preview_mode >= ALL_FINE_PREVIEWS)) {
				client.image_received(property->device);
			} else if (!strncmp(property->name, CCD_IMAGE_PROPERTY_NAME, INDIGO_NAME_SIZE)) {
				// the upload mode is the one of this frame, a sequence changes it only between batches
				if (!download_blob_async(property, &client.imager_downloading, client.consume_is_exposing(property->device), client.saves_remotely(property->device))) {
					client.m_logger->log(property, error_message);
				}
			} else if (!strncmp(property->name, AGENT_IMAGER_DOWNLOAD_IMAGE_PROPERTY_NAME, INDIGO_NAME_SIZE)) {
				if (!download_blob_async(property, &client.imager_downloading_saved_frame, true)) {
					client.m_logger->log(property, error_message);
				}
			} else if (!strncmp(property->name, CCD_PREVIEW_IMAGE_PROPERTY_NAME, INDIGO_NAME_SIZE) && (conf.preview_mode > GUIDER_COARSE_PREVIEW)) {
				if (!download_blob_async(property, &client.imager_downloading, client.is_exposing(property->device))) {
					client.m_logger->log(property, error_message);
				}
			}
		} else if (!strncmp(property->device, "Guider Agent", 12)) {
			if ((!strncmp(property->name, CCD_PREVIEW_IMAGE_PROPERTY_NAME, INDIGO_NAME_SIZE)) && (conf.preview_mode == NO_PREVIEWS)) {
				return;
			}
			if ((!strncmp(property->name, CCD_IMAGE_PROPERTY_NAME, INDIGO_NAME_SIZE)) && (conf.preview_mode > NO_PREVIEWS)) {
				return;
			}
			if (!download_blob_async(property, &client.guider_downloading)) {
				indigo_error(error_message);
			}
		} else {
			indigo_log("BLOB: Skipping download of %s.%s", property->device, property->name);
			//download_blob_async(property, &client.other_downloading, client.is_exposing(property->device));
		}
	} else if(property->state == INDIGO_BUSY_STATE && property->perm != INDIGO_WO_PERM) {
		for (int row = 0; row < property->count; row++) {
			emit(client.obsolete_preview(property, &property->items[row]));
		}
	} else {
		for (int row = 0; row < property->count; row++) {
			emit(client.no_preview(property, &property->items[row]));
		}
	}
}

static indigo_result client_define_property(indigo_client *client, indigo_device *device, indigo_property *property, const char *message) {
	Q_UNUSED(device);

	if (!processed_device(property->device)) return INDIGO_OK;

	//indigo_error(" ----> Defining property [%s] on device [%s]\n", property->name, property->device);

	IndigoClient &client_instance = IndigoClient::instance();

	client_instance.update_save_blob(property);

	if (property->type == INDIGO_BLOB_VECTOR) {
		//reset download flags
		if (!strncmp(property->device, "Imager Agent", 12)) {
			if (!strncmp(property->name, CCD_IMAGE_PROPERTY_NAME, INDIGO_NAME_SIZE)) {
				client_instance.imager_downloading = 0;  // Changed from .store(0)
			} else if (!strncmp(property->name, AGENT_IMAGER_DOWNLOAD_IMAGE_PROPERTY_NAME, INDIGO_NAME_SIZE)) {
				client_instance.imager_downloading_saved_frame = 0;  // Changed from .store(0)
			}
		} else if (!strncmp(property->device, "Guider Agent", 12)) {
			client_instance.guider_downloading = 0;  // Changed from .store(0)
		} else {
			client_instance.other_downloading = 0;  // Changed from .store(0)
		}
		if (device->version < INDIGO_VERSION_2_0)
			client_instance.m_logger->log(property, "BLOB can be used in INDI legacy mode");
		if (client_instance.blobs_enabled()) { // Enagle blob and let adapter decide URL or ALSO
				indigo_enable_blob(client, property, INDIGO_ENABLE_BLOB);
		}
		handle_blob_property(property);
	}

	if (message) {
		char *message_copy;
		message_copy = (char*)malloc(INDIGO_VALUE_SIZE);
		if (message_copy) {
			strncpy(message_copy, message, INDIGO_VALUE_SIZE);
			message_copy[INDIGO_VALUE_SIZE - 1] = '\0';
		}
		emit(IndigoClient::instance().property_defined(property, message_copy));
	} else {
		emit(IndigoClient::instance().property_defined(property, NULL));
	}
	return INDIGO_OK;
}


static indigo_result client_update_property(indigo_client *client, indigo_device *device, indigo_property *property, const char *message) {
	Q_UNUSED(client);
	Q_UNUSED(device);

	if (!processed_device(property->device)) return INDIGO_OK;

	//indigo_error(" ----> Updating property [%s] on device [%s]\n", property->name, property->device);

	IndigoClient::instance().update_save_blob(property);

	if (property->type == INDIGO_BLOB_VECTOR) {
		handle_blob_property(property);
	}

	if (message) {
		char *message_copy;
		message_copy = (char*)malloc(INDIGO_VALUE_SIZE);
		if (message_copy) {
			strncpy(message_copy, message, INDIGO_VALUE_SIZE);
			message_copy[INDIGO_VALUE_SIZE - 1] = '\0';
		}
		emit(IndigoClient::instance().property_changed(property, message_copy));
	} else {
		emit(IndigoClient::instance().property_changed(property, NULL));
	}
	return INDIGO_OK;
}


static indigo_result client_delete_property(indigo_client *client, indigo_device *device, indigo_property *property, const char *message) {
	Q_UNUSED(client);
	Q_UNUSED(device);
	indigo_debug("Deleting property [%s] on device [%s]\n", property->name, property->device);

	if (!processed_device(property->device)) return INDIGO_OK;

	if (property->type == INDIGO_BLOB_VECTOR) {
		for (int row = 0; row < property->count; row++) {
			emit(IndigoClient::instance().remove_preview(property, &property->items[row]));
		}
	}

	if (client_match_device_prefix_property(property, "Imager Agent", AGENT_START_PROCESS_PROPERTY_NAME)) {
		IndigoClient::instance().remove_is_exposing_entry(property->device);
	} else if (client_match_device_prefix_property(property, "Imager Agent", CCD_UPLOAD_MODE_PROPERTY_NAME)) {
		IndigoClient::instance().forget_upload_mode(property->device);
	}

	indigo_property *property_copy = (indigo_property*)malloc(sizeof(indigo_property));
	memcpy(property_copy, property, sizeof(indigo_property));
	property_copy->count = 0;

	if (message) {
		char *msg;
		msg = (char*)malloc(INDIGO_VALUE_SIZE);
		if (msg) {
			strncpy(msg, message, INDIGO_VALUE_SIZE);
			msg[INDIGO_VALUE_SIZE - 1] = '\0';
		}
		emit(IndigoClient::instance().property_deleted(property_copy, msg));
	} else {
		emit(IndigoClient::instance().property_deleted(property_copy, NULL));
	}
	return INDIGO_OK;
}

#ifdef INDIGO_VERSION_3
static indigo_result client_receive_message(indigo_client *client, indigo_device *device, indigo_property *property, const char *message) {
	Q_UNUSED(client);

	if (!message) return INDIGO_OK;

	char *message_copy;
	message_copy = (char*)malloc(INDIGO_VALUE_SIZE);
	snprintf(message_copy, INDIGO_VALUE_SIZE, "%s", message);
	if (message_copy) {
		if (property) {
			char *device_name_copy = (char*)malloc(INDIGO_NAME_SIZE);
			if (device_name_copy) {
				strncpy(device_name_copy, property->device, INDIGO_NAME_SIZE);
				device_name_copy[INDIGO_NAME_SIZE - 1] = '\0';
			}

			char *property_name_copy = NULL;
			if (
				strcmp(property->name, OK_PROPERTY->name) != 0 &&
				strcmp(property->name, ALERT_PROPERTY->name) != 0 &&
				strcmp(property->name, BUSY_PROPERTY->name) != 0 &&
				strcmp(property->name, IDLE_PROPERTY->name) != 0
			) {
				property_name_copy = (char*)malloc(INDIGO_NAME_SIZE);
				if (property_name_copy) {
					strncpy(property_name_copy, property->name, INDIGO_NAME_SIZE);
					property_name_copy[INDIGO_NAME_SIZE - 1] = '\0';
				}
			}
			emit(IndigoClient::instance().message_received_v3(device_name_copy, property_name_copy, property->state, message_copy));
		} else {
			emit(IndigoClient::instance().message_received_v3(NULL, NULL, 0, message_copy));
		}
	}

	return INDIGO_OK;
}
#else
static indigo_result client_receive_message(indigo_client *client, indigo_device *device, const char *message) {
	Q_UNUSED(client);

	if (!message) return INDIGO_OK;

	//indigo_error(" ----> Message from device [%s]: %s\n", device ? device->name : "Unknown", message);

	char *message_copy;
	message_copy = (char*)malloc(INDIGO_VALUE_SIZE);
	if (message_copy) {
		if ((device) && (device->name[0]) && (device->name[0] != '@')) {
			// We have device name
			snprintf(message_copy, INDIGO_VALUE_SIZE, "%s: %s", device->name, message);
		} else {
			snprintf(message_copy, INDIGO_VALUE_SIZE, "%s", message);
		}
		emit(IndigoClient::instance().message_received_v2(NULL, message_copy));
	}
	return INDIGO_OK;
}
#endif

static indigo_result client_detach(indigo_client *client) {
	Q_UNUSED(client);
	return INDIGO_OK;
}


indigo_client client = {
	"INDIGO Client", false, NULL, INDIGO_OK, INDIGO_VERSION_CURRENT, NULL,
	client_attach,
	client_define_property,
	client_update_property,
	client_delete_property,
	client_receive_message,
	client_detach
};

void IndigoClient::start(const char *name) {
	indigo_start();
	strncpy(client.name, name, INDIGO_NAME_SIZE);
	indigo_attach_client(&client);
}

void IndigoClient::stop() {
	indigo_debug("Shutting down client...\n");
	indigo_detach_client(&client);
	indigo_stop();
}
