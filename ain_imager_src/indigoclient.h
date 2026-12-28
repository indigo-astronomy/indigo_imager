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


#ifndef INDIGOCLIENT_H
#define INDIGOCLIENT_H

#include <QObject>
#include <QHash>
#include <QByteArray>
#include <QAtomicInt>
#include <QMutex>
#include <indigo/indigo_bus.h>
#include <indigo/indigo_names.h>
#include "logger.h"

static inline bool is_solver_agent(const char *device) {
	return !strncmp(device, "Astrometry Agent", 16) || !strncmp(device, "Platesolver Agent", 17);
}

#if !defined(AGENT_PLATESOLVER_PA_STATE_ACCURACY_WARNING_ITEM_NAME)
#define AGENT_PLATESOLVER_PA_STATE_ACCURACY_WARNING_ITEM_NAME	"ACCURACY_WARNING"
#endif
#if !defined(AGENT_GUIDER_STATS_CORR_RESPONSE_RA_ITEM_NAME)
#define AGENT_GUIDER_STATS_CORR_RESPONSE_RA_ITEM_NAME "CORR_RESPONSE_RA"
#endif
#if !defined(AGENT_GUIDER_STATS_CORR_RESPONSE_DEC_ITEM_NAME)
#define AGENT_GUIDER_STATS_CORR_RESPONSE_DEC_ITEM_NAME "CORR_RESPONSE_DEC"
#endif
#if !defined(AGENT_GUIDER_STATS_RMSE_RA_ST_ITEM_NAME)
#define AGENT_GUIDER_STATS_RMSE_RA_ST_ITEM_NAME "RMSE_RA_ST"
#endif
#if !defined(AGENT_GUIDER_STATS_RMSE_DEC_ST_ITEM_NAME)
#define AGENT_GUIDER_STATS_RMSE_DEC_ST_ITEM_NAME "RMSE_DEC_ST"
#endif
#if !defined(AGENT_GUIDER_STATS_RMSE_RA_S_ST_ITEM_NAME)
#define AGENT_GUIDER_STATS_RMSE_RA_S_ST_ITEM_NAME "RMSE_RA_S_ST"
#endif
#if !defined(AGENT_GUIDER_STATS_RMSE_DEC_S_ST_ITEM_NAME)
#define AGENT_GUIDER_STATS_RMSE_DEC_S_ST_ITEM_NAME "RMSE_DEC_S_ST"
#endif


#if !defined(AGENT_GUIDER_CORRECTION_MODE_PPEC_ITEM_NAME)
#define AGENT_GUIDER_CORRECTION_MODE_PPEC_ITEM_NAME "PPEC"
#define AGENT_GUIDER_SETTINGS_PPEC_REACTIVE_GAIN_RA_ITEM_NAME "PPEC_REACTIVE_GAIN_RA"
#define AGENT_GUIDER_SETTINGS_PPEC_PRED_GAIN_RA_ITEM_NAME "PPEC_PREDICTION_GAIN_RA"
#define AGENT_GUIDER_SETTINGS_PPEC_PERIOD_RA_ITEM_NAME "PPEC_PERIOD_RA"
#define AGENT_GUIDER_SETTINGS_PPEC_RETAIN_MODEL_RA_ITEM_NAME "PPEC_RETAIN_MODEL_RA"
#define AGENT_GUIDER_STATS_PPEC_LEARNING_ITEM_NAME "PPEC_LEARNING"
#define AGENT_GUIDER_STATS_PPEC_PERIOD_ITEM_NAME "PPEC_PERIOD"
#define AGENT_GUIDER_RESET_PPEC_PROPERTY_NAME "AGENT_GUIDER_RESET_PPEC"
#define AGENT_GUIDER_RESET_PPEC_ITEM_NAME "RESET"
#endif

/*
 Multi Kernel GP guiding - the same shape as PPEC, with a second stage that
 models a period of its own. Guarded separately, an SDK can have PPEC and
 still predate this.
*/
#if !defined(AGENT_GUIDER_CORRECTION_MODE_MKGP_ITEM_NAME)
#define AGENT_GUIDER_CORRECTION_MODE_MKGP_ITEM_NAME "MKGP"
#define AGENT_GUIDER_SETTINGS_MKGP_REACTIVE_GAIN_RA_ITEM_NAME "MKGP_REACTIVE_GAIN_RA"
#define AGENT_GUIDER_SETTINGS_MKGP_PRED_GAIN_RA_ITEM_NAME "MKGP_PREDICTION_GAIN_RA"
#define AGENT_GUIDER_SETTINGS_MKGP_PERIOD_RA_ITEM_NAME "MKGP_PERIOD_RA"
#define AGENT_GUIDER_SETTINGS_MKGP_PERIOD2_RA_ITEM_NAME "MKGP_PERIOD2_RA"
#define AGENT_GUIDER_SETTINGS_MKGP_RETAIN_MODEL_RA_ITEM_NAME "MKGP_RETAIN_MODEL_RA"
#define AGENT_GUIDER_STATS_MKGP_LEARNING_ITEM_NAME "MKGP_LEARNING"
#define AGENT_GUIDER_STATS_MKGP_PERIOD_ITEM_NAME "MKGP_PERIOD"
#define AGENT_GUIDER_STATS_MKGP_PERIOD2_ITEM_NAME "MKGP_PERIOD2"
#define AGENT_GUIDER_RESET_MKGP_PROPERTY_NAME "AGENT_GUIDER_RESET_MKGP"
#define AGENT_GUIDER_RESET_MKGP_ITEM_NAME "RESET"
#endif

/*
 INDIGO 3.x controls field derotation with the ENABLE_FIELD_DEROTATION item of the mount
 agent AGENT_PROCESS_FEATURES property and has dropped the standalone
 AGENT_FIELD_DEROTATION property used by 2.x. Either set of names can be missing
 depending on the SDK we are built against, so define whatever the headers lack.
*/
#if !defined(AGENT_MOUNT_ENABLE_FIELD_DEROTATION_ITEM_NAME)
#define AGENT_MOUNT_ENABLE_FIELD_DEROTATION_ITEM_NAME "ENABLE_FIELD_DEROTATION"
#endif
#if !defined(AGENT_FIELD_DEROTATION_PROPERTY_NAME)
#define AGENT_FIELD_DEROTATION_PROPERTY_NAME "AGENT_FIELD_DEROTATION"
#endif
#if !defined(AGENT_FIELD_DEROTATION_ENABLED_ITEM_NAME)
#define AGENT_FIELD_DEROTATION_ENABLED_ITEM_NAME "ENABLED"
#endif
#if !defined(AGENT_FIELD_DEROTATION_DISABLED_ITEM_NAME)
#define AGENT_FIELD_DEROTATION_DISABLED_ITEM_NAME "DISABLED"
#endif
/* The FIELD_DEROTATION light of AGENT_MOUNT_STATE reports the derotation status. */
#if !defined(AGENT_MOUNT_STATE_PROPERTY_NAME)
#define AGENT_MOUNT_STATE_PROPERTY_NAME "AGENT_MOUNT_STATE"
#endif
#if !defined(AGENT_MOUNT_STATE_FIELD_DEROTATION_ITEM_NAME)
#define AGENT_MOUNT_STATE_FIELD_DEROTATION_ITEM_NAME "FIELD_DEROTATION"
#endif

/*
 Dome names added to INDIGO after 3.0-4, used by the dome tab. Defined here so
 that Ain still builds against an older client.
*/
#if !defined(AGENT_MOUNT_ENABLE_DOME_SLAVING_ITEM_NAME)
#define AGENT_MOUNT_ENABLE_DOME_SLAVING_ITEM_NAME "ENABLE_DOME_SLAVING"
#endif
/*
 The DOME_SLAVING property of the dome itself is what 2.x used and is the
 fallback for an agent without the feature switch. INDIGO 3 keeps it only among
 its obsolete names, the same as AGENT_FIELD_DEROTATION above, so define it
 here for whenever it goes.
*/
#if !defined(DOME_SLAVING_PROPERTY_NAME)
#define DOME_SLAVING_PROPERTY_NAME "DOME_SLAVING"
#endif
#if !defined(DOME_SLAVING_ENABLE_ITEM_NAME)
#define DOME_SLAVING_ENABLE_ITEM_NAME "ENABLED"
#endif
#if !defined(DOME_SLAVING_DISABLE_ITEM_NAME)
#define DOME_SLAVING_DISABLE_ITEM_NAME "DISABLED"
#endif
/* The DOME_SLAVING light of AGENT_MOUNT_STATE reports the slaving status. */
#if !defined(AGENT_MOUNT_STATE_DOME_SLAVING_ITEM_NAME)
#define AGENT_MOUNT_STATE_DOME_SLAVING_ITEM_NAME "DOME_SLAVING"
#endif
/*
 DOME_ON_COORDINATES_SET was called DOME_ON_HORIZONTAL_COORDINATES_SET before
 INDIGO 3, so an older client has the property under the other name. These
 definitions only keep the build going - talking to a pre 3.x dome would need
 the old name sent as well.
*/
#if !defined(DOME_ON_COORDINATES_SET_PROPERTY_NAME)
#define DOME_ON_COORDINATES_SET_PROPERTY_NAME "DOME_ON_COORDINATES_SET"
#endif
#if !defined(DOME_ON_COORDINATES_SET_GOTO_ITEM_NAME)
#define DOME_ON_COORDINATES_SET_GOTO_ITEM_NAME "GOTO"
#endif
#if !defined(DOME_ON_COORDINATES_SET_SYNC_ITEM_NAME)
#define DOME_ON_COORDINATES_SET_SYNC_ITEM_NAME "SYNC"
#endif

/* The physical length of the tube, added to CCD_LENS after 3.0-4. */
#if !defined(CCD_LENS_PHYSICAL_LENGTH_ITEM_NAME)
#define CCD_LENS_PHYSICAL_LENGTH_ITEM_NAME "PHYSICAL_LENGTH"
#endif

// Returns the AGENT_PROCESS_FEATURES ENABLE_FIELD_DEROTATION item of the mount agent,
// or nullptr if the agent does not provide it (INDIGO 2.x).
extern indigo_item *get_derotation_feature_item(const char *mount_agent);

// Returns the AGENT_PROCESS_FEATURES ENABLE_DOME_SLAVING item of the mount agent,
// or nullptr if the agent does not provide it (INDIGO 2.x).
extern indigo_item *get_dome_slaving_feature_item(const char *mount_agent);

extern bool client_match_device_property(indigo_property *property, const char *device_name, const char *property_name);
extern bool client_match_device_no_property(indigo_property *property, const char *device_name);
extern bool client_match_property(indigo_property *property, const char *property_name);
extern bool client_match_item(indigo_item *item, const char *item_name);

class IndigoClient : public QObject
{
	Q_OBJECT
public:
	static IndigoClient& instance();
	bool m_blobs_enabled;

public:
	IndigoClient() : guider_downloading(0), imager_downloading(0), imager_downloading_saved_frame(0), other_downloading(0) {
		m_logger = &Logger::instance();
		m_blobs_enabled = false;
	}

	~IndigoClient() {
		m_is_exposing.clear();
		m_blob_pending.clear();
		m_saved_remotely.clear();
		m_frame_pending.clear();
		stop();
	}

	void enable_blobs(bool enable) {
		m_blobs_enabled = enable;
	};

	bool blobs_enabled() {
		return m_blobs_enabled;
	};

	bool is_exposing(const char* device);
	bool consume_is_exposing(const char* device);
	bool saves_remotely(const char* device);
	void forget_upload_mode(const char* device);
	void image_received(const char* device);
	void remove_is_exposing_entry(const char* device);

	/* The agents chosen in the Capture and the Guide tab, an empty name for none, see not_selected(). */
	void select_imager_agent(const QByteArray &name);
	void select_guider_agent(const QByteArray &name);
	bool not_selected(const char* device);

	void start(const char *name);
	void stop();
	void update_save_blob(indigo_property *property);

	QAtomicInt guider_downloading;
	QAtomicInt imager_downloading;
	QAtomicInt imager_downloading_saved_frame;
	QAtomicInt other_downloading;

	Logger* m_logger;

signals:
	/* No copy of the property will be made with this signals.
	   Do not free().
	   Only parameters ending with _copy must be freed!
	*/
	void property_defined(indigo_property* property, char *message_copy);
	void property_changed(indigo_property* property, char *message_copy);
	void property_deleted(indigo_property* property_copy, char *message_copy);

	/* property is always NULL */
	void message_received_v2(indigo_property* property, char *message_copy);
	void message_received_v3(char* device_name_copy, char *property_name_copy, int property_state, char *message_copy);

	/* saved_remotely: the camera also saved the frame on the server, its upload mode was LOCAL or BOTH */
	void create_preview(indigo_property* property, indigo_item *blob_item_copy, bool save_blob, bool saved_remotely);
	void imager_download_started();
	void imager_download_completed();
	void obsolete_preview(indigo_property* property, indigo_item *item);
	void remove_preview(indigo_property* property, indigo_item *item);
	void no_preview(indigo_property* property, indigo_item *item);

private:
	QMutex m_exposing_mutex;
	QHash<QString, bool> m_is_exposing;
	QHash<QString, bool> m_blob_pending;
	QHash<QString, bool> m_saved_remotely;
	QHash<QString, bool> m_frame_pending;

	QMutex m_selected_mutex;
	QByteArray m_selected_imager;
	QByteArray m_selected_guider;
};

inline IndigoClient& IndigoClient::instance() {
	static IndigoClient* me = nullptr;
	if (!me) me = new IndigoClient();
	return *me;
}

#endif // INDIGOCLIENT_H
