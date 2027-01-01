// Copyright (c) 2020 Rumen G.Bogdanovski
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

#include <utils.h>
#include "exposureprogress.h"
#include "imagerwindow.h"
#include "indigoclient.h"
#include "propertycache.h"
#include "mainthread.h"
#include "conf.h"
#include "widget_state.h"
#include <balancebar.h>
#include <QStringList>
#include <QRegularExpression>
#include <SequenceItemModel.h>

static void get_flip_string(bool flip_enambled, double flip_time, char *message) {
	if (flip_enambled) {
		if (flip_time < 0) {
			snprintf(message, 100, "Meridian flip: <b>ON</b>, pause <b>%s</b> before transit", indigo_dtos(-flip_time, "%02d:%02d:%02d"));
		} else {
			snprintf(message, 100, "Meridian flip: <b>ON</b>, pause <b>%s</b> after transit", indigo_dtos(flip_time, "%02d:%02d:%02d"));
		}
	} else {
		strcpy(message, "Meridian flip: <b>OFF</b>");
	}
}

template<typename W>
static void configure_spinbox(ImagerWindow *w, indigo_item *item, int perm, W *widget) {
	indigo_item *item_copy = nullptr;
	if (item != nullptr) {
		item_copy = (indigo_item *)malloc(sizeof(indigo_item));
		memcpy(item_copy, item, sizeof(indigo_item));
	}
	w->configure_spinbox(widget, item_copy, perm);
}

template<typename W>
void configure_spinbox_template(W *widget, indigo_item *item, int perm) {
	if (item != nullptr) {
		double max = (item->number.max < item->number.value) ? item->number.value : item->number.max;
		double min = (item->number.min > item->number.value) ? item->number.value : item->number.min;
		if (min > max) return;

		/* update only if value has changed, while avoiding roudoff error updates */
		widget->blockSignals(true);
		bool update_tooltip = false;
		if(fabs(widget->minimum() - min) > 1e-15) {
			widget->setMinimum(min);
			update_tooltip = true;
		}
		if(fabs(widget->maximum() - max) > 1e-15) {
			widget->setMaximum(max);
			update_tooltip = true;
		}
		if(fabs(widget->singleStep() - item->number.step) > 1e-15) {
			widget->setSingleStep(item->number.step);
			update_tooltip = true;
		}
		if(fabs(widget->value() - item->number.value) > 1e-15) {
			widget->setValue(item->number.value);
		}
		if (update_tooltip) {
			char tooltip[INDIGO_VALUE_SIZE];
			if (item->number.format[strlen(item->number.format) - 1] == 'm') {
				snprintf (
					tooltip,
					sizeof(tooltip),
					"%s, range: [%s, %s] step: %s",
					item->label, indigo_dtos(item->number.min, NULL),
					indigo_dtos(item->number.max, NULL),
					indigo_dtos(item->number.step, NULL)
				);
			} else {
				char format[1600];
				snprintf (
					format,
					sizeof(format),
					"%s, range: [%s, %s] step: %s",
					item->label, item->number.format,
					item->number.format,
					item->number.format
				);
				snprintf (
					tooltip,
					sizeof(tooltip),
					format,
					item->number.min,
					item->number.max,
					item->number.step
				);
			}
			widget->setToolTip(tooltip);
		}
		widget->blockSignals(false);
	}
	if (perm == INDIGO_RO_PERM) {
		widget->setEnabled(false);
	} else {
		widget->setEnabled(true);
	}
	if (item != nullptr) {
		free(item);
	}
}

void ImagerWindow::configure_spinbox_int(QSpinBox *widget, indigo_item *item, int perm) {
	configure_spinbox_template(widget, item, perm);
}

void ImagerWindow::configure_spinbox_double(QDoubleSpinBox *widget, indigo_item *item, int perm) {
	configure_spinbox_template(widget, item, perm);
}

static void change_combobox_selection(ImagerWindow *w, indigo_property *property, QComboBox *combobox) {
	w->set_widget_state(combobox, property->state);
	for (int i = 0; i < property->count; i++) {
		if (property->items[i].sw.value) {
			QString item = QString(property->items[i].label);
			w->set_combobox_current_text(combobox, item);
			indigo_debug("[SELECT] %s\n", item.toUtf8().data());
			break;
		}
	}
}

// should be redesigned - crashes sometimes...
static void add_items_to_combobox(ImagerWindow *w, indigo_property *property, QComboBox *items_combobox) {
	w->clear_combobox(items_combobox);
	for (int i = 0; i < property->count; i++) {
		QString item = QString(property->items[i].label);
		w->add_combobox_item(items_combobox, item, QString(property->items[i].name));
		if (property->items[i].sw.value) {
			w->set_combobox_current_text(items_combobox, item);
		}
	}
}

static void add_items_to_sequence_model(indigo_property *property, const char *type, int parameter_index) {
	QStringList items;
	for (int i = 0; i < property->count; i++) {
		items.append(QString(property->items[i].label));
	}
	SequenceItemModel::instance().setComboOptions(type, parameter_index, items);
}

static void add_items_to_combobox_filtered(ImagerWindow *w, indigo_property *property, const char *begins_with, QComboBox *items_combobox, bool append = false) {
	if (!append) {
		w->clear_combobox(items_combobox);
		w->add_combobox_item(items_combobox, QString("None"), QString(""));
	}
	for (int i = 0; i < property->count; i++) {
		if (strncmp(property->items[i].name, begins_with, strlen(begins_with))) {
			indigo_debug("[DOES NOT MATCH mode] '%s' skipped\n", begins_with);
			continue;
		}
		QString item = QString(property->items[i].label);
		w->add_combobox_item(items_combobox, item, QString(property->items[i].name));
		if (property->items[i].sw.value) {
			w->set_combobox_current_text(items_combobox, item);
		}
	}
}

static void change_combobox_selection_filtered(ImagerWindow *w, indigo_property *property, const char *begins_with, QComboBox *combobox) {
	w->set_widget_state(combobox, property->state);
	bool selected = false;
	for (int i = 0; i < property->count; i++) {
		if (property->items[i].sw.value && !strncmp(property->items[i].name, begins_with, strlen(begins_with))) {
			QString item = QString(property->items[i].label);
			w->set_combobox_current_text(combobox, item);
			indigo_debug("[SELECT] %s\n", item.toUtf8().data());
			selected = true;
			break;
		}
	}
	if (!selected) {
		w->set_combobox_current_index(combobox, 0);
		indigo_debug("[SELECT None]");
	}
}

void update_ccd_image_file(ImagerWindow *w, indigo_property *property) {
	if (property->state != INDIGO_OK_STATE) {
		w->m_last_remote_image_file = QString();
		return;
	}
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], CCD_IMAGE_FILE_ITEM_NAME)) {
			w->m_last_remote_image_file = QString(property->items[i].text.value);
			char message[PATH_LEN+100];
			// the dot of both places when Ain saves the frame too, as save_blob_item() does: the frame of
			// an exposure batch, also of a sequence or a scheduler task, downloaded whole, with an object name
			QString object_name = w->m_remote_object_name.trimmed();
			bool saved_locally =
				conf.preview_mode < ALL_FINE_PREVIEWS &&
				IndigoClient::instance().is_exposing(property->device) &&
				(conf.save_noname_images || (!object_name.isEmpty() && object_name != DEFAULT_OBJECT_NAME));
			const char *indicator = saved_locally ? SAVE_REMOTE_INDICATOR : PREVIEW_REMOTE_INDICATOR;
			snprintf(message, sizeof(message), "%s Image saved remotely as: '%s'", indicator, w->m_last_remote_image_file.toUtf8().constData());
			w->window_log(message);
			break;
		}
	}
}

void update_focus_failreturn(ImagerWindow *w, indigo_property *property) {
	w->set_enabled(w->m_focuser_failreturn_cbox, true);
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_IMAGER_FOCUS_FAILURE_RESTORE_ITEM_NAME)) {
			w->set_checkbox_checked(w->m_focuser_failreturn_cbox, property->items[i].sw.value);
			break;
		}
	}
}

void update_cooler_onoff(ImagerWindow *w, indigo_property *property) {
	w->set_enabled(w->m_cooler_onoff, true);
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], CCD_COOLER_ON_ITEM_NAME)) {
			w->set_checkbox_checked(w->m_cooler_onoff, property->items[i].sw.value);
			w->m_fn_ctx.cooler_on = property->items[i].sw.value;
			break;
		}
	}
}

void update_mount_ra_dec(ImagerWindow *w, indigo_property *property, bool update_input=false) {
	indigo_debug("change %s", property->name);
	double ra = 0, ra_tgt = 0;
	double dec = 0, dec_tgt = 0;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], MOUNT_EQUATORIAL_COORDINATES_RA_ITEM_NAME)) {
			ra = property->items[i].number.value;
			ra_tgt = property->items[i].number.target;
		} else if (client_match_item(&property->items[i], MOUNT_EQUATORIAL_COORDINATES_DEC_ITEM_NAME)) {
			dec = property->items[i].number.value;
			dec_tgt = property->items[i].number.target;
		}
	}

	if (update_input && w->m_mount_ra_input->text() == "" && w->m_mount_dec_input->text() == "") {
		w->set_text(w->m_mount_ra_input, indigo_dtos(ra_tgt, "%d:%02d:%04.1f"));
		w->set_text(w->m_mount_dec_input, indigo_dtos(dec_tgt, "%d:%02d:%04.1f"));
	}

	w->m_mount_ra = ra;
	w->m_mount_dec = dec;

	QString ra_str(indigo_dtos(ra, "%d: %02d:%04.1f"));
	QString dec_str(indigo_dtos(dec, "%d' %02d %04.1f"));
	w->set_lcd(w->m_mount_ra_label, ra_str, property->state);
	w->set_lcd(w->m_mount_dec_label, dec_str, property->state);

	w->set_widget_state(w->m_mount_goto_button, property->state);
	w->set_widget_state(w->m_mount_sync_button, property->state);
	if (property->state == INDIGO_BUSY_STATE) {
		w->set_enabled(w->m_mount_sync_button, false);
	} else {
		w->set_enabled(w->m_mount_sync_button, true);
	}
}

void update_mount_az_alt(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	double az = 0;
	double alt = 0;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], MOUNT_HORIZONTAL_COORDINATES_AZ_ITEM_NAME)) {
			az = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], MOUNT_HORIZONTAL_COORDINATES_ALT_ITEM_NAME)) {
			alt = property->items[i].number.value;
		}
	}

	int state = AIN_OK_STATE;
	if (alt < 10) {
		state = AIN_ALERT_STATE;
	} else if (alt < 30) {
		state = AIN_WARNING_STATE;
	}

	QString az_str(indigo_dtos(az, "%d° %02d' %04.1f\""));
	w->set_text(w->m_mount_az_label, az_str);
	w->set_widget_state(w->m_mount_az_label, state);

	QString alt_str(indigo_dtos(alt, "%d° %02d' %04.1f\""));
	w->set_text(w->m_mount_alt_label, alt_str);
	w->set_widget_state(w->m_mount_alt_label, state);
}

void update_mount_lst(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	QString lst_str;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], MOUNT_LST_TIME_ITEM_NAME)) {
			lst_str = QString(indigo_dtos(property->items[i].number.value, "%02d:%02d:%02d"));
		}
	}
	w->set_text(w->m_mount_lst_label, lst_str);
	w->set_widget_state(w->m_mount_lst_label, property->state);
}

void update_mount_display_coordinates(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	QString ttr_str, transit_str;
	double rise = 0, set = 0, ttr = 0;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_MOUNT_DISPLAY_COORDINATES_TIME_TO_TRANSIT_ITEM_NAME)) {
			ttr = property->items[i].number.value;
			ttr_str = QString(indigo_dtos(ttr, "%d:%02d:%02d"));
		}
		if (client_match_item(&property->items[i], AGENT_MOUNT_DISPLAY_COORDINATES_TRANSIT_ITEM_NAME)) {
			transit_str = QString(indigo_dtos(property->items[i].number.value, "%d:%02d:%02d"));
		}
		if (client_match_item(&property->items[i], AGENT_MOUNT_DISPLAY_COORDINATES_RISE_ITEM_NAME)) {
			rise = property->items[i].number.value;
		}
		if (client_match_item(&property->items[i], AGENT_MOUNT_DISPLAY_COORDINATES_SET_ITEM_NAME)) {
			set = property->items[i].number.value;
		}
		if (client_match_item(&property->items[i], AGENT_MOUNT_DISPLAY_COORDINATES_PARALLACTIC_ANGLE_ITEM_NAME)) {
			w->set_text(w->m_rotator_pa_label, QString(indigo_dtos(property->items[i].number.value, "%d° %02d' %04.1f\"")));
		}
		if (client_match_item(&property->items[i], AGENT_MOUNT_DISPLAY_COORDINATES_DEROTATION_RATE_ITEM_NAME)) {
			w->set_text(w->m_rotator_ror_label, QString("%1 \"/s").arg(property->items[i].number.value, 0, 'f', 3));
		}
	}
	w->set_text(w->m_mount_ttr_label, ttr_str);
	if (ttr < 0) { // < 0 means meridian passed
		w->set_widget_state(w->m_mount_ttr_label, INDIGO_OK_STATE);
	} else	if (ttr < 5.0/60) {  // 5 min
		w->set_widget_state(w->m_mount_ttr_label, INDIGO_ALERT_STATE);
	} else if (ttr < 20.0/60) { // 20 min
		w->set_widget_state(w->m_mount_ttr_label, INDIGO_BUSY_STATE);
	} else {
		w->set_widget_state(w->m_mount_ttr_label, INDIGO_OK_STATE);
	}

	QString tooltip_str = QString("<p><b>Rise / Transit / Set</b> (UTC)</p>");
	if (rise == 0 && set == 0) { // never rises
		tooltip_str +=
			QString("Rise: never rises <br>") +
			QString("Transit: ") + transit_str + "<br>" +
			QString("Set: never rises");
	} else if (rise == 0 && set == 24) { // never sets
		tooltip_str +=
			QString("Rise: circumpolar<br>") +
			QString("Transit: ") + transit_str + "<br>" +
			QString("Set: circumpolar");
	} else {
		tooltip_str +=
			QString("Rise: ") + QString(indigo_dtos(rise, "%2d:%02d:%02d")) + "<br>" +
			QString("Transit: ") + transit_str + "<br>" +
			QString("Set: ") + QString(indigo_dtos(set, "%2d:%02d:%02d"));
	}
	w->m_mount_ttr_label->setToolTip(tooltip_str);
}

void update_mount_side_of_pier(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	bool east = false;
	bool west = false;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], MOUNT_SIDE_OF_PIER_WEST_ITEM_NAME)) {
			if (property->items[i].sw.value) west = true;
		} else if (client_match_item(&property->items[i], MOUNT_SIDE_OF_PIER_EAST_ITEM_NAME)) {
			if (property->items[i].sw.value) east = true;
		}
	}

	if (east) {
		w->set_text(w->m_mount_side_of_pier_label, "Side of pier: East");
		w->set_widget_state(w->m_mount_side_of_pier_label, property->state);
	} else if (west) {
		w->set_text(w->m_mount_side_of_pier_label, "Side of pier: West");
		w->set_widget_state(w->m_mount_side_of_pier_label, property->state);
	} else {
		w->set_text(w->m_mount_side_of_pier_label, "Side of pier: Unknown");
		w->set_widget_state(w->m_mount_side_of_pier_label, INDIGO_ALERT_STATE);
	}

	/* The dome view puts the tube on that side of the pier. Unknown leaves it
	   to work the side out from the pointing, counterweight down. */
	if (east) {
		w->set_dome_side_of_pier(DomeView::SideOfPierEast);
	} else if (west) {
		w->set_dome_side_of_pier(DomeView::SideOfPierWest);
	} else {
		w->set_dome_side_of_pier(DomeView::SideOfPierAuto);
	}
}

void update_mount_park(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	bool parked = false;
	bool unparked = false;

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], MOUNT_PARK_PARKED_ITEM_NAME)) {
			parked = property->items[i].sw.value;
		} else if (client_match_item(&property->items[i], MOUNT_PARK_UNPARKED_ITEM_NAME)) {
			unparked = property->items[i].sw.value;
		}
	}

	w->set_enabled(w->m_mount_park_cbox, true);
	w->set_widget_state(w->m_mount_park_cbox, property->state);
	if (property->state == INDIGO_BUSY_STATE) {
		w->set_text(w->m_mount_park_cbox, "Parking...");
		w->set_checkbox_state(w->m_mount_park_cbox, Qt::PartiallyChecked);
	} else {
		if (parked) {
			w->set_text(w->m_mount_park_cbox, "Parked");
			w->set_checkbox_state(w->m_mount_park_cbox, Qt::Checked);
		} else {
			w->set_text(w->m_mount_park_cbox, "Unparked");
			w->set_checkbox_state(w->m_mount_park_cbox, Qt::Unchecked);
		}
	}
}

void update_mount_home(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	bool at_home = false;

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], MOUNT_HOME_ITEM_NAME)) {
			at_home = property->items[i].sw.value;
		}
	}

	w->set_enabled(w->m_mount_home_cbox, true);
	w->set_widget_state(w->m_mount_home_cbox, property->state);
	if (property->state == INDIGO_BUSY_STATE) {
		w->set_text(w->m_mount_home_cbox, "Going home...");
		w->set_checkbox_state(w->m_mount_home_cbox, Qt::PartiallyChecked);
	} else {
		if (at_home) {
			w->set_text(w->m_mount_home_cbox, "At home");
			w->set_checkbox_state(w->m_mount_home_cbox, Qt::Checked);
		} else {
			w->set_text(w->m_mount_home_cbox, "Go home");
			w->set_checkbox_state(w->m_mount_home_cbox, Qt::Unchecked);
		}
	}
}

void update_mount_track(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	bool on = false;
	bool off = false;

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], MOUNT_TRACKING_ON_ITEM_NAME)) {
			on = property->items[i].sw.value;
		} else if (client_match_item(&property->items[i], MOUNT_TRACKING_OFF_ITEM_NAME)) {
			off = property->items[i].sw.value;
		}
	}

	w->set_enabled(w->m_mount_track_cbox, true);
	w->set_widget_state(w->m_mount_track_cbox, property->state);
	if (property->state == INDIGO_BUSY_STATE) {
		w->set_checkbox_state(w->m_mount_track_cbox, Qt::PartiallyChecked);
	} else {
		if (on) {
			w->set_text(w->m_mount_track_cbox, "Tracking");
			w->set_checkbox_state(w->m_mount_track_cbox, Qt::Checked);
		} else {
			w->set_text(w->m_mount_track_cbox, "Not Tracking");
			w->set_checkbox_state(w->m_mount_track_cbox, Qt::Unchecked);
		}
	}
}

void update_mount_agent_sync_time(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	bool sync_mount = false;
	bool sync_dome = false;

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_SET_HOST_TIME_MOUNT_ITEM_NAME)) {
			sync_mount = property->items[i].sw.value;
		} else if (client_match_item(&property->items[i], AGENT_SET_HOST_TIME_DOME_ITEM_NAME)) {
			sync_dome = property->items[i].sw.value;
		}
	}

	w->set_enabled(w->m_mount_sync_time_cbox, true);
	if (sync_mount) {
		w->set_checkbox_state(w->m_mount_sync_time_cbox, Qt::Checked);
	} else {
		w->set_checkbox_state(w->m_mount_sync_time_cbox, Qt::Unchecked);
	}
}

void update_mount_slew_rates(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);

	w->set_enabled(w->m_mount_guide_rate_cbox, true);
	w->set_enabled(w->m_mount_center_rate_cbox, true);
	w->set_enabled(w->m_mount_find_rate_cbox, true);
	w->set_enabled(w->m_mount_max_rate_cbox, true);
	w->set_checkbox_state(w->m_mount_guide_rate_cbox, Qt::Unchecked);
	w->set_checkbox_state(w->m_mount_center_rate_cbox, Qt::Unchecked);
	w->set_checkbox_state(w->m_mount_find_rate_cbox, Qt::Unchecked);
	w->set_checkbox_state(w->m_mount_max_rate_cbox, Qt::Unchecked);

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], MOUNT_SLEW_RATE_GUIDE_ITEM_NAME)) {
			if (property->items[i].sw.value) w->set_checkbox_state(w->m_mount_guide_rate_cbox, Qt::Checked);
		} else if (client_match_item(&property->items[i], MOUNT_SLEW_RATE_CENTERING_ITEM_NAME)) {
			if (property->items[i].sw.value) w->set_checkbox_state(w->m_mount_center_rate_cbox, Qt::Checked);
		} else if (client_match_item(&property->items[i], MOUNT_SLEW_RATE_FIND_ITEM_NAME)) {
			if (property->items[i].sw.value) w->set_checkbox_state(w->m_mount_find_rate_cbox, Qt::Checked);
		} else if (client_match_item(&property->items[i], MOUNT_SLEW_RATE_MAX_ITEM_NAME)) {
			if (property->items[i].sw.value) w->set_checkbox_state(w->m_mount_max_rate_cbox, Qt::Checked);
		}
	}
}

void update_mount_gps_lon_lat_elev(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	double lon = 0;
	double lat = 0;
	double elev = 0;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], GEOGRAPHIC_COORDINATES_LONGITUDE_ITEM_NAME)) {
			lon = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], GEOGRAPHIC_COORDINATES_LATITUDE_ITEM_NAME)) {
			lat = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], GEOGRAPHIC_COORDINATES_ELEVATION_ITEM_NAME)) {
			elev = property->items[i].number.value;
		}
	}

	QString lon_str(indigo_dtos(lon, "%d° %02d' %04.1f\""));
	w->set_text(w->m_gps_longitude, lon_str);
	w->set_widget_state(w->m_gps_longitude, property->state);

	QString lat_str(indigo_dtos(lat, "%d° %02d' %04.1f\""));
	w->set_text(w->m_gps_latitude, lat_str);
	w->set_widget_state(w->m_gps_latitude, property->state);

	QString elev_str = QString::number(elev);
	w->set_text(w->m_gps_elevation, elev_str);
	w->set_widget_state(w->m_gps_elevation, property->state);
}

void update_mount_lon_lat(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	double lon = 0;
	double lat = 0;
	double target_lon = 0;
	double target_lat = 0;

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], GEOGRAPHIC_COORDINATES_LONGITUDE_ITEM_NAME)) {
			lon = property->items[i].number.value;
			target_lon = property->items[i].number.target;
		} else if (client_match_item(&property->items[i], GEOGRAPHIC_COORDINATES_LATITUDE_ITEM_NAME)) {
			lat = property->items[i].number.value;
			target_lat = property->items[i].number.target;
		}
	}

	QString lon_str(indigo_dtos(lon, "%d° %02d' %04.1f\""));
	w->set_text(w->m_mount_longitude, lon_str);
	w->set_widget_state(w->m_mount_longitude, property->state);
	w->set_lineedit_text(w->m_mount_lon_input, indigo_dtos(target_lon, "%d:%02d:%04.1f"));

	QString lat_str(indigo_dtos(lat, "%d° %02d' %04.1f\""));
	w->set_text(w->m_mount_latitude, lat_str);
	w->set_widget_state(w->m_mount_latitude, property->state);
	w->set_lineedit_text(w->m_mount_lat_input, indigo_dtos(target_lat, "%d:%02d:%04.1f"));
}

void update_mount_gps_utc(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], UTC_TIME_ITEM_NAME)) {
			w->set_text(w->m_gps_utc, property->items[i].text.value);
		}
	}

	w->set_widget_state(w->m_gps_utc, property->state);
}

void update_mount_utc(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], UTC_TIME_ITEM_NAME)) {
			w->set_text(w->m_mount_utc, property->items[i].text.value);
		}
	}

	w->set_widget_state(w->m_mount_utc, property->state);
}

void update_mount_gps_status(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);

	for (int i = 0; i < property->count; i++) {
		if (property->items[i].light.value != INDIGO_IDLE_STATE) {
			w->set_text(w->m_gps_status, property->items[i].label);
			if (property->items[i].light.value == INDIGO_OK_STATE) {
				w->set_widget_state(w->m_gps_status, AIN_OK_STATE);
			} else {
				w->set_widget_state(w->m_gps_status, property->items[i].light.value);
			}
			break;
		}
	}
}

void update_solver_agent_wcs(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	double ra = 0;
	double dec = 0;
	double angle = 0;
	double scale = 0;
	double width = 0;
	double height = 0;
	int parity = 0;
	double index_used = 0;
	int wcs_state = -1;

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_PLATESOLVER_WCS_RA_ITEM_NAME)) {
			ra = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_WCS_DEC_ITEM_NAME)) {
			dec = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_WCS_ANGLE_ITEM_NAME)) {
			angle = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_WCS_WIDTH_ITEM_NAME)) {
			width = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_WCS_HEIGHT_ITEM_NAME)) {
			height = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_WCS_SCALE_ITEM_NAME)) {
			scale = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_WCS_PARITY_ITEM_NAME)) {
			parity = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_WCS_INDEX_ITEM_NAME)) {
			index_used = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_WCS_STATE_ITEM_NAME)) {
			wcs_state = (int)property->items[i].number.value;
		}
	}
	bool update_pa_buttons = true;
	indigo_property *sp = properties.get(property->device, AGENT_START_PROCESS_PROPERTY_NAME);
	if (sp) {
		for (int i = 0; i < sp->count; i++) {
			if (
				(
					client_match_item(&sp->items[i], AGENT_PLATESOLVER_START_CALCULATE_PA_ERROR_ITEM_NAME) ||
					client_match_item(&sp->items[i], AGENT_PLATESOLVER_START_RECALCULATE_PA_ERROR_ITEM_NAME)
				) && (
					sp->items[i].sw.value
				)
			) {
				update_pa_buttons = false;
				break;
			}
		}
	}

	double telescope_ra = ra;
	double telescope_dec = dec;
	char selected_mount_agent[INDIGO_NAME_SIZE];
	w->get_selected_mount_agent(selected_mount_agent);
	indigo_property *p = properties.get(selected_mount_agent, MOUNT_EQUATORIAL_COORDINATES_PROPERTY_NAME);
	if (p) {
		for (int i = 0; i < p->count; i++) {
			if (client_match_item(&p->items[i], MOUNT_EQUATORIAL_COORDINATES_RA_ITEM_NAME)) {
				telescope_ra = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], MOUNT_EQUATORIAL_COORDINATES_DEC_ITEM_NAME)) {
				telescope_dec = p->items[i].number.value;
			}
		}
	}
	// Set WCS data to the appropriate image
	if (w->m_last_solver_source.startsWith("Imager Agent")) {
		auto im = (preview_image &)w->m_imager_viewer->pixmapItem()->image();
		im.set_wcs_data(ra * 15, dec, telescope_ra * 15, telescope_dec, angle, parity, scale);
		w->m_imager_viewer->setImage(im);
	} else if (w->m_last_solver_source.startsWith("Guider Agent")) {
		auto im = (preview_image &)w->m_guider_viewer->pixmapItem()->image();
		im.set_wcs_data(ra * 15, dec, telescope_ra * 15, telescope_dec, angle, parity, scale);
		w->m_guider_viewer->setImage(im);
	} else if (ImageViewer *viewer = qobject_cast<ImageViewer*>(w->m_visible_viewer)) {
		auto im = (preview_image &)viewer->pixmapItem()->image();
		// if solved from file set telescope ra and dec to solved
		im.set_wcs_data(ra * 15, dec, ra * 15, dec, angle, parity, scale);
		viewer->setImage(im);
	}

	w->set_widget_state(w->m_mount_solve_and_center_button, property->state);
	w->set_widget_state(w->m_mount_solve_and_sync_button, property->state);
	w->set_widget_state(w->m_mount_precise_goto_button, property->state);
	w->set_widget_state(w->m_solve_button, property->state);
	if (update_pa_buttons) {
		w->set_widget_state(w->m_mount_start_pa_button, property->state);
		w->set_widget_state(w->m_mount_recalculate_pe_button, property->state);
	}
	w->set_enabled(w->m_load_coords_button, false);
	if (property->state == INDIGO_OK_STATE) {
		w->m_last_solver_source = "";
		if (wcs_state == INDIGO_SOLVER_STATE_IDLE) {
			if (scale != 0) {
				w->set_text(w->m_solver_status_label1, "<img src=\":resource/led-green.png\"> Solved");
				w->set_text(w->m_solver_status_label2, "<img src=\":resource/led-green.png\"> Solved");
				w->set_enabled(w->m_load_coords_button, true);
			} else {
				w->set_text(w->m_solver_status_label1, "<img src=\":resource/led-grey.png\"> Idle");
				w->set_text(w->m_solver_status_label2, "<img src=\":resource/led-grey.png\"> Idle");
			}
		} else if (wcs_state == INDIGO_SOLVER_STATE_GOTO) {
			w->set_text(w->m_solver_status_label1, "<img src=\":resource/led-orange.png\"> Slewing telescope");
			w->set_text(w->m_solver_status_label2, "<img src=\":resource/led-orange.png\"> Slewing telescope");
		}
		w->set_enabled(w->m_mount_solve_and_center_button, true);
		w->set_enabled(w->m_mount_solve_and_sync_button, true);
		w->set_enabled(w->m_mount_precise_goto_button, true);
		//w->set_enabled(w->m_solve_button, true);
		w->m_solve_button->setIcon(QIcon(":resource/play.png"));
	} else if (property->state == INDIGO_ALERT_STATE) {
		w->m_last_solver_source = "";
		w->set_enabled(w->m_mount_solve_and_center_button, true);
		w->set_enabled(w->m_mount_solve_and_sync_button, true);
		w->set_enabled(w->m_mount_precise_goto_button, true);
		//w->set_enabled(w->m_solve_button, true);
		w->m_solve_button->setIcon(QIcon(":resource/play.png"));
		if (scale == 0) {
			w->set_text(w->m_solver_status_label1, "<img src=\":resource/led-red.png\"> No solution");
			w->set_text(w->m_solver_status_label2, "<img src=\":resource/led-red.png\"> No solution");
		} else {
			w->set_text(w->m_solver_status_label1, "<img src=\":resource/led-red.png\"> Sync failed");
			w->set_text(w->m_solver_status_label2, "<img src=\":resource/led-red.png\"> Sync failed");
		}
	} else if (property->state == INDIGO_BUSY_STATE) {
		w->set_enabled(w->m_mount_solve_and_center_button, false);
		w->set_enabled(w->m_mount_solve_and_sync_button, false);
		w->set_enabled(w->m_mount_precise_goto_button, false);
		//w->set_enabled(w->m_solve_button, false);
		w->m_solve_button->setIcon(QIcon(":resource/stop.png"));
		if (wcs_state == -1) {
			w->set_text(w->m_solver_status_label1, "<img src=\":resource/led-orange.png\"> Solving frame");
			w->set_text(w->m_solver_status_label2, "<img src=\":resource/led-orange.png\"> Solving frame");
		} else if (wcs_state == INDIGO_SOLVER_STATE_SOLVING) {
			w->set_text(w->m_solver_status_label1, "<img src=\":resource/led-orange.png\"> Solving frame");
			w->set_text(w->m_solver_status_label2, "<img src=\":resource/led-orange.png\"> Solving frame");
		} else if (wcs_state == INDIGO_SOLVER_STATE_SYNCING) {
			w->set_text(w->m_solver_status_label1, "<img src=\":resource/led-orange.png\"> Syncing telescope");
			w->set_text(w->m_solver_status_label2, "<img src=\":resource/led-orange.png\"> Syncing telescope");
		} else if (wcs_state == INDIGO_SOLVER_STATE_CENTERING) {
			w->set_text(w->m_solver_status_label1, "<img src=\":resource/led-orange.png\"> Centering telescope");
			w->set_text(w->m_solver_status_label2, "<img src=\":resource/led-orange.png\"> Centering telescope");
		} else if (wcs_state == INDIGO_SOLVER_STATE_GOTO) {
			w->set_text(w->m_solver_status_label1, "<img src=\":resource/led-orange.png\"> Slewing telescope");
			w->set_text(w->m_solver_status_label2, "<img src=\":resource/led-orange.png\"> Slewing telescope");
		} else {
			w->set_text(w->m_solver_status_label1, "<img src=\":resource/led-orange.png\"> Waiting for image");
			w->set_text(w->m_solver_status_label2, "<img src=\":resource/led-orange.png\"> Waiting for image");
		}
	}

	if (property->state == INDIGO_BUSY_STATE) {
		w->set_enabled(w->m_solver_ra_hint, false);
		w->set_enabled(w->m_solver_dec_hint, false);
	} else {
		w->set_enabled(w->m_solver_ra_hint, true);
		w->set_enabled(w->m_solver_dec_hint, true);
	}

	QString ra_str(indigo_dtos(ra, "%dh %02d' %04.1f\""));
	w->set_text(w->m_solver_ra_solution, ra_str);
	w->set_widget_state(w->m_solver_ra_solution, property->state);

	QString dec_str(indigo_dtos(dec, "%d° %02d' %04.1f\""));
	w->set_text(w->m_solver_dec_solution, dec_str);
	w->set_widget_state(w->m_solver_dec_solution, property->state);

	char buf_str[64];
	snprintf(buf_str, 64, "%.3f°", angle);
	w->set_text(w->m_solver_angle_solution, buf_str);
	w->set_widget_state(w->m_solver_angle_solution, property->state);

	snprintf(buf_str, 64, "%.3f\"/px", scale * 3600); // we want it in "
	w->set_text(w->m_solver_scale_solution, buf_str);
	w->set_widget_state(w->m_solver_scale_solution, property->state);

	snprintf(buf_str, 64, "%.3f° x %.3f°", width, height);
	w->set_text(w->m_solver_fsize_solution, buf_str);
	w->set_widget_state(w->m_solver_fsize_solution, property->state);

	QString parity_str = QString::number(parity);
	if (parity == 1) {
		parity_str = QString("positive");
	} else if (parity == -1) {
		parity_str = QString("negative");
	} else {
		parity_str = QString("N/A");
	}
	w->set_text(w->m_solver_parity_solution, parity_str);
	w->set_widget_state(w->m_solver_parity_solution, property->state);

	QString index_str = QString::number(index_used);
	w->set_text(w->m_solver_usedindex_solution, index_str);
	w->set_widget_state(w->m_solver_usedindex_solution, property->state);
}

void update_solver_agent_hints(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	double ra = 0;
	double dec = 0;

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_PLATESOLVER_HINTS_RA_ITEM_NAME)) {
			ra = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_HINTS_DEC_ITEM_NAME)) {
			dec = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_HINTS_RADIUS_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_solver_radius_hint);
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_HINTS_SCALE_ITEM_NAME)) {
			indigo_item item_copy;
			memcpy(&item_copy, &property->items[i], sizeof(indigo_item));
			item_copy.number.value *= 3600.0;
			item_copy.number.target *= 3600.0;
			item_copy.number.min = -0.1;
			item_copy.number.step = 0.1;
			item_copy.number.max *= 3600.0;
			configure_spinbox(w, &item_copy, property->perm, w->m_solver_scale_hint);
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_HINTS_PARITY_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_solver_parity_hint);
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_HINTS_DOWNSAMPLE_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_solver_ds_hint);
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_HINTS_DEPTH_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_solver_depth_hint);
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_HINTS_CPU_LIMIT_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_solver_tlimit_hint);
		}
	}

	QString ra_str(indigo_dtos(ra, "%d:%02d:%04.1f"));
	w->set_lineedit_text(w->m_solver_ra_hint, ra_str);
	w->set_widget_state(w->m_solver_ra_hint, property->state);

	QString dec_str(indigo_dtos(dec, "%d:%02d:%04.1f"));
	w->set_lineedit_text(w->m_solver_dec_hint, dec_str);
	w->set_widget_state(w->m_solver_dec_hint, property->state);
}

int update_solver_agent_pa_error(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	double total_error = 0;
	double alt_error = 0;
	double az_error = 0;
	bool alt_correction_up = false;
	bool az_correction_cw = false;
	int state = -1;
	int accuracy_warning = 0;

	w->set_widget_state(w->m_mount_start_pa_button, property->state);
	w->set_widget_state(w->m_mount_recalculate_pe_button, property->state);
	if (property->state == INDIGO_OK_STATE || property->state == INDIGO_IDLE_STATE || property->state == INDIGO_ALERT_STATE) {
		w->set_enabled(w->m_mount_start_pa_button, true);
		w->set_enabled(w->m_mount_recalculate_pe_button, true);
	} else if (property->state == INDIGO_BUSY_STATE) {
		w->set_enabled(w->m_mount_start_pa_button, false);
		w->set_enabled(w->m_mount_recalculate_pe_button, false);
	}

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_PLATESOLVER_PA_STATE_DEC_DRIFT_2_ITEM_NAME)) {
			//ha_error = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_PA_STATE_ITEM_NAME)) {
			state = (int)property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_PA_STATE_DEC_DRIFT_3_ITEM_NAME)) {
			//dec_error = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_PA_STATE_POLAR_ERROR_ITEM_NAME)) {
			total_error = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_PA_STATE_ALT_CORRECTION_UP_ITEM_NAME)) {
			alt_correction_up = (bool)property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_PA_STATE_AZ_CORRECTION_CW_ITEM_NAME)) {
			az_correction_cw = (bool)property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_PA_STATE_ALT_ERROR_ITEM_NAME)) {
			alt_error = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_PA_STATE_AZ_ERROR_ITEM_NAME)) {
			az_error = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_PA_STATE_ACCURACY_WARNING_ITEM_NAME)) {
			accuracy_warning = (int)property->items[i].number.value;
		}
	}

	char alt_correction_str[50] = "Error";
	char az_correction_str[50] = "Error";
	char total_error_str[50] = "Error";
	if (state == -1 || state == INDIGO_POLAR_ALIGN_IDLE || property->state == INDIGO_BUSY_STATE) {
		sprintf(alt_correction_str, "N/A");
		sprintf(az_correction_str, "N/A");
		sprintf(total_error_str, "N/A");
		//w->updatePolarAlignmentOverlay(0, 0);
		//w->showPolarAlignmentOverlayMarker(false);
	} else if (state == INDIGO_POLAR_ALIGN_RECALCULATE || property->state == INDIGO_OK_STATE) {
		sprintf(alt_correction_str, "%+.2f'  move %s", alt_error * 60, alt_correction_up ? "Up ↑" : "Down ↓");
		sprintf(az_correction_str, "%+.2f'  move %s", az_error * 60, az_correction_cw ? "C.W. ↻" : "C.C.W. ↺");
		sprintf(total_error_str, "%.2f'", total_error * 60);
		//w->updatePolarAlignmentOverlay(az_error * 60, alt_error * 60);
		//w->showPolarAlignmentOverlayMarker(true);
	}

	char message[50] = "Idle";
	switch (state) {
	case INDIGO_POLAR_ALIGN_IDLE:
		w->updatePolarAlignmentOverlay(0, 0);
		w->showPolarAlignmentOverlayMarker(false);
		w->setPolarAlignmentOverlayWarning(false);
		break;
	case INDIGO_POLAR_ALIGN_START:
		w->updatePolarAlignmentOverlay(0, 0);
		w->showPolarAlignmentOverlayMarker(false);
		w->setPolarAlignmentOverlayWarning(false);
		strcpy(message, "Slewing to initial position");
		break;
	case INDIGO_POLAR_ALIGN_REFERENCE_1:
		w->updatePolarAlignmentOverlay(0, 0);
		w->showPolarAlignmentOverlayMarker(false);
		w->setPolarAlignmentOverlayWarning(false);
		strcpy(message, "Measuring point 1");
		break;
	case INDIGO_POLAR_ALIGN_REFERENCE_2:
		strcpy(message, "Measuring point 2");
		break;
	case INDIGO_POLAR_ALIGN_REFERENCE_3:
		strcpy(message, "Measuring point 3");
		break;
	case INDIGO_POLAR_ALIGN_RECALCULATE:
		strcpy(message, "Recalculating");
		break;
	case INDIGO_POLAR_ALIGN_IN_PROGRESS:
		w->updatePolarAlignmentOverlay(az_error * 60, alt_error * 60);
		w->showPolarAlignmentOverlayMarker(true);
		w->setPolarAlignmentOverlayWarning(accuracy_warning);
		strcpy(message, "In progress");
		break;
	}
	char label_str[100];
	if (property->state == INDIGO_OK_STATE) {
		if (state == INDIGO_POLAR_ALIGN_IDLE) {
			snprintf(label_str, 100, "<img src=\":resource/led-grey.png\"> %s", message);
		} else {
			snprintf(label_str, 100, "<img src=\":resource/led-green.png\"> %s", message);
		}
	} else if (property->state == INDIGO_BUSY_STATE) {
		snprintf(label_str, 100, "<img src=\":resource/led-orange.png\"> %s", message);
	} else if (property->state == INDIGO_ALERT_STATE) {
		snprintf(label_str, 100, "<img src=\":resource/led-red.png\"> %s", message);
	} else {
		snprintf(label_str, 100, "<img src=\":resource/led-grey.png\"> %s", message);
	}
	w->set_text(w->m_pa_status_label, label_str);

	w->set_text(w->m_pa_error_az_label, az_correction_str);
	w->set_text(w->m_pa_error_alt_label, alt_correction_str);
	w->set_text(w->m_pa_error_label, total_error_str);
	return state;
}

void update_solver_agent_pa_settings(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_PLATESOLVER_PA_SETTINGS_EXPOSURE_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_solver_exposure3);
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_PA_SETTINGS_HA_MOVE_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_pa_move_ha);
		} else if (client_match_item(&property->items[i], AGENT_PLATESOLVER_PA_SETTINGS_COMPENSATE_REFRACTION_ITEM_NAME)) {
			w->set_enabled(w->m_pa_refraction_cbox, true);
			w->set_enabled(w->m_mount_start_pa_button, true);
			w->set_enabled(w->m_mount_recalculate_pe_button, true);
			w->set_checkbox_checked(w->m_pa_refraction_cbox, (bool)property->items[i].number.value);
		}
	}
}

static void update_ccd_temperature(ImagerWindow *w, indigo_property *property, QLineEdit *current_temp, QDoubleSpinBox *set_temp, bool update_value = false) {
	indigo_debug("change %s", property->name);
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], CCD_TEMPERATURE_ITEM_NAME)) {
			if (update_value) {
				configure_spinbox(w, &property->items[i], property->perm, set_temp);
				w->set_spinbox_value(set_temp, property->items[i].number.target);
			} else {
				configure_spinbox(w, nullptr, property->perm, set_temp);
			}
			indigo_debug("change %s = %f", property->items[i].name, property->items[i].number.value);
			char temperature[INDIGO_VALUE_SIZE];
			snprintf(temperature, INDIGO_VALUE_SIZE, "%.1f", property->items[i].number.value);
			w->set_text(current_temp, temperature);
			w->set_widget_state(current_temp, property->state);
		}
	}
}

void update_cooler_power(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], CCD_COOLER_POWER_ITEM_NAME)) {
			indigo_debug("change %s = %f", property->items[i].name, property->items[i].number.value);
			char power[INDIGO_VALUE_SIZE];
			snprintf(power, INDIGO_VALUE_SIZE, "%.1f%%", property->items[i].number.value);
			w->set_text(w->m_cooler_pwr, power);
			w->set_widget_state(w->m_cooler_pwr, property->state);
		}
	}
}

void update_focuser_temperature(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], FOCUSER_TEMPERATURE_ITEM_NAME)) {
			indigo_debug("change %s = %f", property->items[i].name, property->items[i].number.value);
			char temperature[INDIGO_VALUE_SIZE];
			snprintf(temperature, INDIGO_VALUE_SIZE, "%.1f", property->items[i].number.value);
			w->set_text(w->m_focuser_temperature, temperature);
			w->set_widget_state(w->m_focuser_temperature, property->state);
		}
	}
}

void update_focuser_mode(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	bool automatic = false;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], FOCUSER_MODE_AUTOMATIC_ITEM_NAME)) {
			automatic = property->items[i].sw.value;
		}
	}
	w->set_enabled(w->m_temperature_compensation_cbox, true);
	if (property->state == INDIGO_BUSY_STATE) {
		w->set_checkbox_state(w->m_temperature_compensation_cbox, Qt::PartiallyChecked);
	} else {
		if (automatic) {
			w->set_checkbox_state(w->m_temperature_compensation_cbox, Qt::Checked);
			//w->set_enabled(w->m_focusing_button, false);
			//w->set_enabled(w->m_focusing_in_button, false);
			//w->set_enabled(w->m_focusing_out_button, false);
		} else {
			w->set_checkbox_state(w->m_temperature_compensation_cbox, Qt::Unchecked);
			//w->set_enabled(w->m_focusing_button, true);
			//w->set_enabled(w->m_focusing_in_button, true);
			//w->set_enabled(w->m_focusing_out_button, true);
		}
	}
}

void update_focuser_temperature_compensation_steps(ImagerWindow *w, indigo_property *property) {
	indigo_debug("Set %s", property->name);
	for (int i = 0; i < property->count; i++) {
		indigo_debug("Set %s = %f", property->items[i].name, property->items[i].number.value);
		if (client_match_item(&property->items[i], FOCUSER_COMPENSATION_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_focuser_temperature_compensation_steps);
		}
	}
}

void update_agent_imager_batch_dithering(ImagerWindow *w, indigo_property *property) {
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_IMAGER_BATCH_FRAMES_TO_SKIP_BEFORE_DITHER_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_dither_skip);
		}
	}
}

void update_agent_imager_gain_offset_property(ImagerWindow *w, indigo_property *property) {
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], CCD_GAIN_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_imager_gain);
			SequenceItemModel::instance().setNumericRange(SC_SET_GAIN, 0, property->items[i].number.min, property->items[i].number.max);
			SequenceItemModel::instance().setNumericIncrement(SC_SET_GAIN, 0, property->items[i].number.step);
			w->m_fn_ctx.gain = (int)property->items[i].number.value;
		} else if (client_match_item(&property->items[i], CCD_OFFSET_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_imager_offset);
			SequenceItemModel::instance().setNumericRange(SC_SET_OFFSET, 0, property->items[i].number.min, property->items[i].number.max);
			SequenceItemModel::instance().setNumericIncrement(SC_SET_OFFSET, 0, property->items[i].number.step);
			w->m_fn_ctx.offset = (int)property->items[i].number.value;
		}
	}
}

void update_agent_imager_binning_property(ImagerWindow *w, indigo_property *property) {
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], CCD_BIN_HORIZONTAL_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_imager_bin_x);
			w->m_fn_ctx.bin_x = (int)property->items[i].number.value;
		} else if (client_match_item(&property->items[i], CCD_BIN_VERTICAL_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_imager_bin_y);
			w->m_fn_ctx.bin_y = (int)property->items[i].number.value;
		}
	}
}

void update_agent_guider_gain_offset_property(ImagerWindow *w, indigo_property *property) {
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], CCD_GAIN_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guider_gain);
		} else if (client_match_item(&property->items[i], CCD_OFFSET_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guider_offset);
		}
	}
}

void update_agent_guider_focal_length_property(ImagerWindow *w, indigo_property *property) {
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], CCD_LENS_FOCAL_LENGTH_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guider_focal_lenght);
			break;
		}
	}
}

void update_agent_process_features(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);

	w->set_enabled(w->m_imager_dither_cbox, true);
	w->set_checkbox_state(w->m_imager_dither_cbox, Qt::Unchecked);

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_IMAGER_ENABLE_DITHERING_FEATURE_ITEM_NAME)) {
			if (property->items[i].sw.value) w->set_checkbox_state(w->m_imager_dither_cbox, Qt::Checked);
			break;
		}
	}
}

void update_focuser_poition(ImagerWindow *w, indigo_property *property, bool update_input = false) {
	indigo_debug("change %s", property->name);
	for (int i = 0; i < property->count; i++) {
		if (update_input && client_match_item(&property->items[i], FOCUSER_POSITION_ITEM_NAME)) {
			indigo_debug("change target %s = %f", property->items[i].name, property->items[i].number.target);
			configure_spinbox(w, &property->items[i], property->perm, w->m_focus_position);
			w->set_spinbox_value(w->m_focus_position, property->items[i].number.target);
			SequenceItemModel::instance().setNumericRange(SC_SET_FOCUSER_POSITION, 0, property->items[i].number.min, property->items[i].number.max);
			SequenceItemModel::instance().setNumericIncrement(SC_SET_FOCUSER_POSITION, 0, property->items[i].number.step);
		}
		if (client_match_item(&property->items[i], FOCUSER_STEPS_ITEM_NAME)) {
			w->set_widget_state(w->m_focus_steps, property->state);
			indigo_debug("change %s = %f", property->items[i].name, property->items[i].number.value);
			configure_spinbox(w, &property->items[i], property->perm, w->m_focus_steps);
		}
		if (client_match_item(&property->items[i], FOCUSER_POSITION_ITEM_NAME)) {
			w->set_widget_state(w->m_focus_position_label, property->state);
			char position[INDIGO_VALUE_SIZE];
			snprintf(position, INDIGO_VALUE_SIZE, "%7d", (int)property->items[i].number.value);
			w->set_text(w->m_focus_position_label, position);
			w->m_fn_ctx.focus_pos = (int)property->items[i].number.value;
		}
	}
	if (property->state == INDIGO_BUSY_STATE) {
		w->m_focus_position_button->setIcon(QIcon(":resource/stop.png"));
	} else {
		w->m_focus_position_button->setIcon(QIcon(":resource/play.png"));
	}
}

void update_rotator_poition(ImagerWindow *w, indigo_property *property, bool update_input = false) {
	indigo_debug("change %s", property->name);
	w->set_rotator_pick_enabled(true);
	for (int i = 0; i < property->count; i++) {
		if (update_input && client_match_item(&property->items[i], ROTATOR_POSITION_ITEM_NAME)) {
			indigo_debug("change target %s = %f", property->items[i].name, property->items[i].number.target);
			configure_spinbox(w, &property->items[i], property->perm, w->m_rotator_position);
			w->set_spinbox_value(w->m_rotator_position, property->items[i].number.target);
			SequenceItemModel::instance().setNumericRange(SC_SET_ROTATOR_ANGLE, 0, property->items[i].number.min, property->items[i].number.max);
			SequenceItemModel::instance().setNumericIncrement(SC_SET_ROTATOR_ANGLE, 0, property->items[i].number.step);
		}
		if (client_match_item(&property->items[i], ROTATOR_RELATIVE_MOVE_ITEM_NAME)) {
			w->set_widget_state(w->m_rotator_relative, property->state);
			indigo_debug("change %s = %f", property->items[i].name, property->items[i].number.target);
			configure_spinbox(w, &property->items[i], property->perm, w->m_rotator_relative);
			w->set_spinbox_value(w->m_rotator_relative, abs(property->items[i].number.target));
		}
		if (client_match_item(&property->items[i], ROTATOR_POSITION_ITEM_NAME)) {
			w->set_widget_state(w->m_rotator_position_label, property->state);
			char position[INDIGO_VALUE_SIZE];
			snprintf(position, INDIGO_VALUE_SIZE, "%.3f°", property->items[i].number.value);
			w->set_text(w->m_rotator_position_label, position);
			w->set_rotator_limits(property->items[i].number.min, property->items[i].number.max);
			w->set_rotator_target(property->items[i].number.target);
			w->set_rotator_position(
				property->items[i].number.value,
				property->state == INDIGO_BUSY_STATE
			);
		}
	}
	/* While it moves the button aborts the move, so it shows a stop sign. */
	if (property->state == INDIGO_BUSY_STATE) {
		w->set_button_icon(w->m_rotator_position_button, ":resource/stop.png");
	} else {
		w->set_button_icon(w->m_rotator_position_button, ":resource/play.png");
	}
}

void update_rotator_reverse(ImagerWindow *w, indigo_property *property) {
	w->set_enabled(w->m_rotator_reverse_cbox, true);
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], ROTATOR_DIRECTION_REVERSED_ITEM_NAME)) {
			w->set_checkbox_checked(w->m_rotator_reverse_cbox, property->items[i].sw.value);
			/* A reversed rotator counts its angles the other way, the view
			   turns with it. */
			w->set_rotator_reversed(property->items[i].sw.value);
			break;
		}
	}
}

/* Radius drawn when there is no dome at all, in meters - just a ring to frame
   the telescope. */
#define NO_DOME_RADIUS 1.5

/*
 Ain does not ask what kind of dome it is, the properties say enough, and the
 flags for them are set as they are defined. A dome that reports no azimuth
 cannot turn, so it is drawn as a clamshell. One that turns and has a slit as
 wide as itself opens half the sky, so it is a half dome. One that turns and
 has a narrower slit is a classic dome.
*/
void update_dome_view_type(ImagerWindow *w) {
	if (!w->m_have_dome) {
		/* Nothing over the telescope - an open clamshell, so the view still
		   shows where the telescope points. */
		w->set_dome_type(DomeView::DomeTypeClamshell);
		w->set_dome_dimensions(NO_DOME_RADIUS, NO_DOME_RADIUS, 0, 0, 0, 0);
		w->set_dome_azimuth(0, false);
		w->set_dome_shutter(1.0, false);
	} else if (!w->m_have_azimuth) {
		/* It does not turn. Its shutter still follows DOME_SHUTTER. */
		w->set_dome_type(DomeView::DomeTypeClamshell);
		w->set_dome_azimuth(0, false);
	} else if (w->m_wide_slit) {
		w->set_dome_type(DomeView::DomeTypeHalfDome);
	} else {
		w->set_dome_type(DomeView::DomeTypeClassic);
	}
}

/* DOME_DIMENSION is in meters, which is what DomeView takes. */
void update_dome_dimensions(ImagerWindow *w, indigo_property *property) {
	double radius = 0, shutter_width = 0, offset_ns = 0, offset_ew = 0, offset_vertical = 0, ota_offset = 0;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], DOME_RADIUS_ITEM_NAME)) {
			radius = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], DOME_SHUTTER_WIDTH_ITEM_NAME)) {
			shutter_width = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], DOME_MOUNT_PIVOT_OFFSET_NS_ITEM_NAME)) {
			offset_ns = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], DOME_MOUNT_PIVOT_OFFSET_EW_ITEM_NAME)) {
			offset_ew = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], DOME_MOUNT_PIVOT_VERTICAL_OFFSET_ITEM_NAME)) {
			offset_vertical = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], DOME_MOUNT_PIVOT_OTA_OFFSET_ITEM_NAME)) {
			ota_offset = property->items[i].number.value;
		}
	}
	w->m_have_dome = true;
	w->m_wide_slit = (radius > 0 && shutter_width >= 2 * radius);
	w->set_dome_dimensions(radius, shutter_width, offset_ns, offset_ew, offset_vertical, ota_offset);
}

void update_dome_azimuth(ImagerWindow *w, indigo_property *property, bool update_input = false) {
	w->m_have_dome = true;
	w->m_have_azimuth = true;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], DOME_HORIZONTAL_COORDINATES_AZ_ITEM_NAME)) {
			w->set_dome_azimuth(property->items[i].number.value, property->state == INDIGO_BUSY_STATE);

			char azimuth[INDIGO_VALUE_SIZE];
			snprintf(azimuth, INDIGO_VALUE_SIZE, "%.2f°", property->items[i].number.value);
			w->set_text(w->m_dome_az_label, azimuth);
			w->set_widget_state(w->m_dome_az_label, property->state);

			w->set_enabled(w->m_dome_az, true);
			/* Leave the entry alone while the dome is moving, it is what the
			   user typed to send it there. */
			if (update_input && property->state != INDIGO_BUSY_STATE) {
				configure_spinbox(w, &property->items[i], property->perm, w->m_dome_az);
				/* The sequencer item takes the same range as the dome. Its step is
				   0 for most domes, so the increment is left at its default. */
				SequenceItemModel::instance().setNumericRange(SC_DOME_SLEW, 0, property->items[i].number.min, property->items[i].number.max);
				if (property->items[i].number.step > 0) {
					SequenceItemModel::instance().setNumericIncrement(SC_DOME_SLEW, 0, property->items[i].number.step);
				}
			}
			w->set_widget_state(w->m_dome_az, property->state);
			w->set_widget_state(w->m_dome_az_goto_button, property->state);
			/* While it slews the button aborts the move, so it shows a stop sign. */
			if (property->state == INDIGO_BUSY_STATE) {
				w->set_button_icon(w->m_dome_az_goto_button, ":resource/stop.png");
			} else {
				w->set_button_icon(w->m_dome_az_goto_button, ":resource/play.png");
			}
			break;
		}
	}
}

/* DOME_SHUTTER only says opened or closed, so the leaves are drawn at one end
   of their travel or the other. */
void update_dome_shutter(ImagerWindow *w, indigo_property *property) {
	bool opened = false;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], DOME_SHUTTER_OPENED_ITEM_NAME)) {
			opened = property->items[i].sw.value;
			break;
		}
	}
	w->set_dome_shutter(opened ? 1.0 : 0.0, property->state == INDIGO_BUSY_STATE);

	w->set_enabled(w->m_dome_shutter_cbox, true);
	w->set_widget_state(w->m_dome_shutter_cbox, property->state);
	/* While it moves the switch already holds what was asked for. */
	if (property->state == INDIGO_BUSY_STATE) {
		w->set_text(w->m_dome_shutter_cbox, opened ? "Opening..." : "Closing...");
		w->set_checkbox_state(w->m_dome_shutter_cbox, Qt::PartiallyChecked);
	} else if (opened) {
		w->set_text(w->m_dome_shutter_cbox, "Shutter open");
		w->set_checkbox_state(w->m_dome_shutter_cbox, Qt::Checked);
	} else {
		w->set_text(w->m_dome_shutter_cbox, "Shutter closed");
		w->set_checkbox_state(w->m_dome_shutter_cbox, Qt::Unchecked);
	}
}

/* DOME_STEPS is the relative move, in degrees. */
void update_dome_steps(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], DOME_STEPS_ITEM_NAME)) {
			w->set_enabled(w->m_dome_relative, true);
			w->set_widget_state(w->m_dome_relative, property->state);
			configure_spinbox(w, &property->items[i], property->perm, w->m_dome_relative);
			break;
		}
	}
}

void update_dome_park(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);
	bool parked = false;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], DOME_PARK_PARKED_ITEM_NAME)) {
			parked = property->items[i].sw.value;
			break;
		}
	}

	w->set_enabled(w->m_dome_park_cbox, true);
	w->set_widget_state(w->m_dome_park_cbox, property->state);
	if (property->state == INDIGO_BUSY_STATE) {
		w->set_text(w->m_dome_park_cbox, parked ? "Parking..." : "Unparking...");
		w->set_checkbox_state(w->m_dome_park_cbox, Qt::PartiallyChecked);
	} else if (parked) {
		w->set_text(w->m_dome_park_cbox, "Parked");
		w->set_checkbox_state(w->m_dome_park_cbox, Qt::Checked);
	} else {
		w->set_text(w->m_dome_park_cbox, "Unparked");
		w->set_checkbox_state(w->m_dome_park_cbox, Qt::Unchecked);
	}
}

/*
 Slaving is the ENABLE_DOME_SLAVING item of AGENT_PROCESS_FEATURES if the mount
 agent provides it (INDIGO 3.x), otherwise the DOME_SLAVING property of the dome
 (INDIGO 2.x). Returns nullptr if the agent does not have the feature item.
*/
indigo_item *get_dome_slaving_feature_item(const char *mount_agent) {
	return properties.get_item(
		mount_agent,
		AGENT_PROCESS_FEATURES_PROPERTY_NAME,
		AGENT_MOUNT_ENABLE_DOME_SLAVING_ITEM_NAME
	);
}

void update_dome_slaving(ImagerWindow *w, indigo_property *property) {
	const bool is_feature = client_match_property(property, AGENT_PROCESS_FEATURES_PROPERTY_NAME);

	indigo_item *item = properties.get_item(
		property,
		is_feature ? AGENT_MOUNT_ENABLE_DOME_SLAVING_ITEM_NAME : DOME_SLAVING_ENABLE_ITEM_NAME
	);
	if (item == nullptr) return;

	w->set_enabled(w->m_dome_slaving_cbox, true);
	w->set_checkbox_checked(w->m_dome_slaving_cbox, item->sw.value);

	/* On 3.x the light of AGENT_MOUNT_STATE drives the status. */
	if (is_feature) return;

	if (property->state == INDIGO_ALERT_STATE) {
		w->set_text(w->m_dome_slaving_status_label, "<img src=\":resource/led-red.png\"> Failed");
	} else if (item->sw.value) {
		w->set_text(w->m_dome_slaving_status_label, "<img src=\":resource/led-green.png\"> Slaved");
	} else {
		w->set_text(w->m_dome_slaving_status_label, "<img src=\":resource/led-grey.png\"> Not slaved");
	}
}

/*
 The DOME_SLAVING light of AGENT_MOUNT_STATE reports the slaving status: OK
 while the slit is kept on the telescope, BUSY while the dome is catching up,
 ALERT on failure and IDLE when slaving is off.
*/
void update_dome_slaving_status(ImagerWindow *w, indigo_property *property) {
	indigo_item *item = properties.get_item(property, AGENT_MOUNT_STATE_DOME_SLAVING_ITEM_NAME);
	if (item == nullptr) return;
	switch (item->light.value) {
		case INDIGO_OK_STATE:
			w->set_text(w->m_dome_slaving_status_label, "<img src=\":resource/led-green.png\"> Slaved");
			break;
		case INDIGO_BUSY_STATE:
			w->set_text(w->m_dome_slaving_status_label, "<img src=\":resource/led-orange.png\"> Slewing");
			break;
		case INDIGO_ALERT_STATE:
			w->set_text(w->m_dome_slaving_status_label, "<img src=\":resource/led-red.png\"> Failed");
			break;
		default:
			w->set_text(w->m_dome_slaving_status_label, "<img src=\":resource/led-grey.png\"> Not slaved");
			break;
	}
}

void update_dome_view_telescope(ImagerWindow *w, indigo_property *property) {
	double az = 0, alt = 0;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], MOUNT_HORIZONTAL_COORDINATES_AZ_ITEM_NAME)) {
			az = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], MOUNT_HORIZONTAL_COORDINATES_ALT_ITEM_NAME)) {
			alt = property->items[i].number.value;
		}
	}
	w->set_dome_telescope(az, alt);
}

void update_dome_view_latitude(ImagerWindow *w, indigo_property *property) {
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], GEOGRAPHIC_COORDINATES_LATITUDE_ITEM_NAME)) {
			w->set_dome_latitude(property->items[i].number.value);
			break;
		}
	}
}

/* CCD_LENS is in centimeters. The tube is drawn as long as the camera says it
   physically is; a folded design is far shorter than its focal length, so the
   focal length is only the fallback for a camera that does not report one. */
void update_dome_view_optics(ImagerWindow *w, indigo_property *property) {
	double aperture = 0, focal_length = 0, physical_length = 0;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], CCD_LENS_APERTURE_ITEM_NAME)) {
			aperture = property->items[i].number.value / 100;
		} else if (client_match_item(&property->items[i], CCD_LENS_FOCAL_LENGTH_ITEM_NAME)) {
			focal_length = property->items[i].number.value / 100;
		} else if (client_match_item(&property->items[i], CCD_LENS_PHYSICAL_LENGTH_ITEM_NAME)) {
			physical_length = property->items[i].number.value / 100;
		}
	}
	w->set_dome_optics(aperture, (physical_length > 0) ? physical_length : focal_length);
}

/*
 Derotation is controlled by the ENABLE_FIELD_DEROTATION item of AGENT_PROCESS_FEATURES
 if the mount agent provides it (INDIGO 3.x), otherwise by the standalone
 AGENT_FIELD_DEROTATION property (INDIGO 2.x). Returns nullptr if the agent
 does not have the feature item.
*/
indigo_item *get_derotation_feature_item(const char *mount_agent) {
	return properties.get_item(
		mount_agent,
		AGENT_PROCESS_FEATURES_PROPERTY_NAME,
		AGENT_MOUNT_ENABLE_FIELD_DEROTATION_ITEM_NAME
	);
}

/*
 The derotation switch is the ENABLE_FIELD_DEROTATION item of AGENT_PROCESS_FEATURES on
 INDIGO 3.x and the legacy AGENT_FIELD_DEROTATION property on 2.x. On 3.x the status
 label is driven by the AGENT_MOUNT_STATE light in update_rotator_derotation_status(),
 so only the checkbox is updated here.
*/
void update_rotator_derotation(ImagerWindow *w, indigo_property *property) {
	const bool is_feature = client_match_property(property, AGENT_PROCESS_FEATURES_PROPERTY_NAME);

	indigo_item *item = properties.get_item(
		property,
		is_feature ? AGENT_MOUNT_ENABLE_FIELD_DEROTATION_ITEM_NAME : AGENT_FIELD_DEROTATION_ENABLED_ITEM_NAME
	);
	if (item == nullptr) return;

	w->set_enabled(w->m_rotator_derotate_cbox, true);
	w->set_checkbox_checked(w->m_rotator_derotate_cbox, item->sw.value);

	if (is_feature) return;

	if (property->state == INDIGO_ALERT_STATE) {
		w->set_text(w->m_derotation_status_label, "<img src=\":resource/led-red.png\"> Failed");
	} else if (item->sw.value) {
		w->set_text(w->m_derotation_status_label, "<img src=\":resource/led-green.png\"> Derotating");
	} else {
		w->set_text(w->m_derotation_status_label, "<img src=\":resource/led-grey.png\"> Stopped");
	}
}

/*
 The FIELD_DEROTATION light of AGENT_MOUNT_STATE reports the derotation status:
 OK while the field is being derotated, BUSY while the rotator is being moved
 to the computed position, ALERT on failure and IDLE when derotation is off.
*/
void update_rotator_derotation_status(ImagerWindow *w, indigo_property *property) {
	indigo_item *item = properties.get_item(property, AGENT_MOUNT_STATE_FIELD_DEROTATION_ITEM_NAME);
	if (item == nullptr) return;
	switch (item->light.value) {
		case INDIGO_OK_STATE:
			w->set_text(w->m_derotation_status_label, "<img src=\":resource/led-green.png\"> Derotating");
			break;
		case INDIGO_BUSY_STATE:
			w->set_text(w->m_derotation_status_label, "<img src=\":resource/led-orange.png\"> Rotating");
			break;
		case INDIGO_ALERT_STATE:
			w->set_text(w->m_derotation_status_label, "<img src=\":resource/led-red.png\"> Failed");
			break;
		default:
			w->set_text(w->m_derotation_status_label, "<img src=\":resource/led-grey.png\"> Stopped");
			break;
	}
}

void update_imager_selection_property(ImagerWindow *w, indigo_property *property) {
	double x = 0, y = 0;
	int size = 0;
	int count = 1;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_IMAGER_SELECTION_X_ITEM_NAME)) {
			x = property->items[i].number.value;
			configure_spinbox(w, &property->items[i], property->perm, w->m_star_x);
		} else if (client_match_item(&property->items[i], AGENT_IMAGER_SELECTION_Y_ITEM_NAME)) {
			y = property->items[i].number.value;
			configure_spinbox(w, &property->items[i], property->perm, w->m_star_y);
		} else if (client_match_item(&property->items[i], AGENT_IMAGER_SELECTION_STAR_COUNT_ITEM_NAME)) {
			count = property->items[i].number.value;
			configure_spinbox(w, &property->items[i], property->perm, w->m_focus_star_count);
		} else if (client_match_item(&property->items[i], AGENT_IMAGER_SELECTION_RADIUS_ITEM_NAME)) {
			//double max = property->items[i].number.value * 2 + 2;
			size = (int)round(property->items[i].number.value * 2 + 1);
			//w->m_focus_graph->set_yaxis_range(0, max);
			configure_spinbox(w, &property->items[i], property->perm, w->m_focus_star_radius);
		}
	}

	QList<QPointF> s_list;
	if (count > 1) {
		for (int i = 2; i <= count; i++) {
			char name[INDIGO_NAME_SIZE];

			sprintf(name, "%s_%d", AGENT_IMAGER_SELECTION_X_ITEM_NAME, i);
			indigo_item *item = indigo_get_item(property, name);
			double x = 0;
			if (item) x = item->number.value;

			sprintf(name, "%s_%d", AGENT_IMAGER_SELECTION_Y_ITEM_NAME, i);
			item = indigo_get_item(property, name);
			double y = 0;
			if (item) y = item->number.value;

			if (x > 0 && y > 0) {
				QPointF sel(x, y);
				s_list.append(sel);
			}
		}
		w->move_resize_focuser_extra_selection(s_list, size);
	}
	w->move_resize_focuser_extra_selection(s_list, size);
	w->move_resize_focuser_selection(x, y, size);
}

void update_guider_selection_property(ImagerWindow *w, indigo_property *property) {
	double x = 0, y = 0;
	int size = 0;
	int count = 1;
	double edge_clipping = 0;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_GUIDER_SELECTION_X_ITEM_NAME)) {
			x = property->items[i].number.value;
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_star_x);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SELECTION_Y_ITEM_NAME)) {
			y = property->items[i].number.value;
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_star_y);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SELECTION_RADIUS_ITEM_NAME)) {
			size = (int)round(property->items[i].number.value * 2 + 1);
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_star_radius);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SELECTION_STAR_COUNT_ITEM_NAME)) {
			count = property->items[i].number.value;
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_star_count);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SELECTION_EDGE_CLIPPING_ITEM_NAME)) {
			edge_clipping = property->items[i].number.value;
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_edge_clipping);
		}
	}

	QList<QPointF> s_list;
	if (count > 1) {
		for (int i = 2; i <= count; i++) {
			char name[INDIGO_NAME_SIZE];

			sprintf(name, "%s_%d", AGENT_GUIDER_SELECTION_X_ITEM_NAME, i);
			indigo_item *item = indigo_get_item(property, name);
			double x = 0;
			if (item) x = item->number.value;

			sprintf(name, "%s_%d", AGENT_GUIDER_SELECTION_Y_ITEM_NAME, i);
			item = indigo_get_item(property, name);
			double y = 0;
			if (item) y = item->number.value;

			if (x > 0 && y > 0) {
				QPointF sel(x, y);
				s_list.append(sel);
			}
		}
		w->move_resize_guider_extra_selection(s_list, size);
	}
	w->move_resize_guider_extra_selection(s_list, size);
	w->move_resize_guider_selection(x, y, size);
	w->resize_guider_edge_clipping(edge_clipping);
}

void update_focus_setup_property(ImagerWindow *w, indigo_property *property) {
	indigo_debug("Set %s", property->name);
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_IMAGER_FOCUS_ITERATIVE_INITIAL_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_initial_step);
		} else if (client_match_item(&property->items[i], AGENT_IMAGER_FOCUS_ITERATIVE_FINAL_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_final_step);
		} else if (client_match_item(&property->items[i], AGENT_IMAGER_FOCUS_UCURVE_SAMPLES_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_ucurve_samples);
		} else if (client_match_item(&property->items[i], AGENT_IMAGER_FOCUS_UCURVE_STEP_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_ucurve_step);
		} else if (client_match_item(&property->items[i], AGENT_IMAGER_FOCUS_BACKLASH_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_focus_backlash);
		} else if (client_match_item(&property->items[i], AGENT_IMAGER_FOCUS_BACKLASH_OVERSHOOT_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_focus_bl_overshoot);
		} else if (client_match_item(&property->items[i], AGENT_IMAGER_FOCUS_STACK_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_focus_stack);
		}
	}
}

void update_focus_estimator_property(ImagerWindow *w, indigo_property *property) {
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_IMAGER_FOCUS_ESTIMATOR_HFD_PEAK_ITEM_NAME)) {
			if (property->items[i].sw.value) {
				w->select_focuser_data(SHOW_HFD);
				w->m_focus_hfd_data.clear();
				w->show_widget(w->m_contrast_stats_frame, false);
				w->show_widget(w->m_bahtinov_stats_frame, false);
				w->show_widget(w->m_hfd_stats_frame, true);
				w->set_text(w->m_initial_step_label, "Initial step:");
				w->set_text(w->m_final_step_label, "Final step:");
				w->show_widget(w->m_initial_step, true);
				w->show_widget(w->m_final_step, true);
				w->show_widget(w->m_ucurve_samples, false);
				w->show_widget(w->m_ucurve_step, false);
				w->m_focus_graph->redraw_data(*(w->m_focus_display_data));
			}
		} else if (client_match_item(&property->items[i], AGENT_IMAGER_FOCUS_ESTIMATOR_RMS_CONTRAST_ITEM_NAME)) {
			if (property->items[i].sw.value) {
				w->select_focuser_data(SHOW_CONTRAST);
				w->m_focus_contrast_data.clear();
				w->show_widget(w->m_hfd_stats_frame, false);
				w->show_widget(w->m_bahtinov_stats_frame, false);
				w->show_widget(w->m_contrast_stats_frame, true);
				w->set_text(w->m_initial_step_label, "Initial step:");
				w->set_text(w->m_final_step_label, "Final step:");
				w->show_widget(w->m_initial_step, true);
				w->show_widget(w->m_final_step, true);
				w->show_widget(w->m_ucurve_samples, false);
				w->show_widget(w->m_ucurve_step, false);
				w->m_focus_graph->redraw_data(*(w->m_focus_display_data));
			}
		} else if (client_match_item(&property->items[i], AGENT_IMAGER_FOCUS_ESTIMATOR_UCURVE_ITEM_NAME)) {
			if (property->items[i].sw.value) {
				w->select_focuser_data(SHOW_HFD);
				w->m_focus_hfd_data.clear();
				w->show_widget(w->m_contrast_stats_frame, false);
				w->show_widget(w->m_bahtinov_stats_frame, false);
				w->show_widget(w->m_hfd_stats_frame, true);
				w->set_text(w->m_initial_step_label, "Sample step:");
				w->set_text(w->m_final_step_label, "Samples:");
				w->show_widget(w->m_initial_step, false);
				w->show_widget(w->m_final_step, false);
				w->show_widget(w->m_ucurve_samples, true);
				w->show_widget(w->m_ucurve_step, true);
				w->m_focus_graph->redraw_data(*(w->m_focus_display_data));
			}
		} else if (client_match_item(&property->items[i], AGENT_IMAGER_FOCUS_ESTIMATOR_BAHTINOV_ITEM_NAME)) {
			if (property->items[i].sw.value) {
				w->select_focuser_data(SHOW_BAHTINOV);
				w->m_focus_bahtinov_data.clear();
				w->show_widget(w->m_hfd_stats_frame, false);
				w->show_widget(w->m_contrast_stats_frame, false);
				w->show_widget(w->m_bahtinov_stats_frame, true);
				w->set_text(w->m_initial_step_label, "Initial step:");
				w->set_text(w->m_final_step_label, "Final step:");
				w->show_widget(w->m_initial_step, true);
				w->show_widget(w->m_final_step, true);
				w->show_widget(w->m_ucurve_samples, false);
				w->show_widget(w->m_ucurve_step, false);
				w->m_focus_graph->redraw_data(*(w->m_focus_display_data));
			}
		}
	}
}

/* The learned model state arrives with the guider statistics, and those only
   come in while guiding. Switching the correction mode therefore has to read the
   new model's figures out of the statistics we last saw, or the labels would go
   on showing the state of the model that was selected before.

   A measured period is busy while the model is still learning and ok once it
   has learned. The second stage of Multi Kernel GP is in addition gated by the
   strength of its spectral line: its weight is shown next to the period, which
   is shown disabled when the stage is switched out. The
   gate is fed by the model's own spectrum, so it reads 0 until enough data is
   in and is judged only once the model has learned. */
void update_gp_model_state(ImagerWindow *w, indigo_property *stats, bool mkgp) {
	double learning = 0, period = 0, period2 = 0, weight2 = 0;
	if (stats) {
		for (int i = 0; i < stats->count; i++) {
			indigo_item *item = &stats->items[i];
			if (client_match_item(item, mkgp ? AGENT_GUIDER_STATS_MKGP_LEARNING_ITEM_NAME : AGENT_GUIDER_STATS_PPEC_LEARNING_ITEM_NAME)) {
				learning = item->number.value;
			} else if (client_match_item(item, mkgp ? AGENT_GUIDER_STATS_MKGP_PERIOD_ITEM_NAME : AGENT_GUIDER_STATS_PPEC_PERIOD_ITEM_NAME)) {
				period = item->number.value;
			} else if (mkgp && client_match_item(item, AGENT_GUIDER_STATS_MKGP_PERIOD2_ITEM_NAME)) {
				period2 = item->number.value;
			} else if (mkgp && client_match_item(item, AGENT_GUIDER_STATS_MKGP_STRENGTH2_ITEM_NAME)) {
				weight2 = item->number.value;
			}
		}
	}
	/* judged as displayed, so a period never reads busy next to "100%" */
	bool learned = learning >= 99.9;
	char label_str[50];
	snprintf(label_str, 50, "Model %.0f%% complete", learning);
	w->set_text(w->m_guider_gp_learning_label, label_str);

	w->set_text(w->m_guider_gp_period_caption_label, mkgp ? "Measured periods:" : "Measured period:");
	if (period > 0) {
		snprintf(label_str, 50, "%.1f s", period);
		w->set_text(w->m_guider_gp_period_label, label_str);
		if (learned) {
			w->set_widget_state(w->m_guider_gp_period_label, INDIGO_OK_STATE);
		} else if (learning > 0) {
			w->set_widget_state(w->m_guider_gp_period_label, INDIGO_BUSY_STATE);
		} else {
			w->set_widget_state(w->m_guider_gp_period_label, INDIGO_IDLE_STATE);
		}
	} else {
		w->set_text(w->m_guider_gp_period_label, "N/A");
		w->set_widget_state(w->m_guider_gp_period_label, INDIGO_IDLE_STATE);
	}

	w->show_widget(w->m_guider_gp_period2_label, mkgp);
	if (!mkgp) {
		return;
	}
	if (period2 > 0) {
		snprintf(label_str, 50, "%.1f s (%.0f%%)", period2, weight2);
		w->set_text(w->m_guider_gp_period2_label, label_str);
		if (!learned && learning > 0) {
			w->set_widget_state(w->m_guider_gp_period2_label, INDIGO_BUSY_STATE);
		} else if (!learned && learning == 0) {
			w->set_widget_state(w->m_guider_gp_period2_label, INDIGO_IDLE_STATE);
		} else if (weight2 < 0.5) {
			w->set_widget_state(w->m_guider_gp_period2_label, AIN_DISABLED_STATE);
		} else {
			w->set_widget_state(w->m_guider_gp_period2_label, INDIGO_OK_STATE);
		}
	} else {
		w->set_text(w->m_guider_gp_period2_label, "N/A");
		w->set_widget_state(w->m_guider_gp_period2_label, INDIGO_IDLE_STATE);
	}
}

void update_guider_correction_property(ImagerWindow *w, indigo_property *property) {
	bool show_i_stack = false;
	if (client_match_property(property, AGENT_GUIDER_CORRECTION_MODE_RA_PROPERTY_NAME)) {
		for (int i = 0; i < property->count; i++) {
			if (client_match_item(&property->items[i], AGENT_GUIDER_CORRECTION_MODE_PI_ITEM_NAME)) {
				if (property->items[i].sw.value) {
					w->m_ra_correction_mode = ImagerWindow::GUIDER_CORRECTION_PI;
					w->set_text(w->m_guide_ra_param1_label, "Aggressiveness (%):");
					w->set_text(w->m_guide_ra_param2_label, "Integral gain:");
					w->show_widget(w->m_guide_ra_param1_label, true);
					w->show_widget(w->m_guide_ra_param2_label, true);

					w->show_widget(w->m_pi_guide_ra_aggr, true);
					w->show_widget(w->m_pi_guide_i_gain_ra, true);
					w->show_widget(w->m_hyst_guide_ra_aggr, false);
					w->show_widget(w->m_hyst_guide_hysteresis_ra, false);
					w->show_widget(w->m_lt_guide_ra_aggr, false);
					w->show_widget(w->m_ppec_guide_reactive_gain_ra, false);
					w->show_widget(w->m_ppec_guide_pred_gain_ra, false);
					w->show_widget(w->m_ppec_guide_period_ra, false);
					w->show_widget(w->m_mkgp_guide_reactive_gain_ra, false);
					w->show_widget(w->m_mkgp_guide_pred_gain_ra, false);
					w->show_widget(w->m_mkgp_guide_period_ra, false);
					w->show_widget(w->m_mkgp_guide_period2_ra, false);
					show_i_stack = true;
				}
			} else if (client_match_item(&property->items[i], AGENT_GUIDER_CORRECTION_MODE_HYSTERESIS_ITEM_NAME)) {
				if (property->items[i].sw.value) {
					w->m_ra_correction_mode = ImagerWindow::GUIDER_CORRECTION_HYSTERESIS;
					w->set_text(w->m_guide_ra_param1_label, "Aggressiveness (%):");
					w->set_text(w->m_guide_ra_param2_label, "Hysteresis (%):");
					w->show_widget(w->m_guide_ra_param1_label, true);
					w->show_widget(w->m_guide_ra_param2_label, true);

					w->show_widget(w->m_pi_guide_ra_aggr, false);
					w->show_widget(w->m_pi_guide_i_gain_ra, false);
					w->show_widget(w->m_hyst_guide_ra_aggr, true);
					w->show_widget(w->m_hyst_guide_hysteresis_ra, true);
					w->show_widget(w->m_lt_guide_ra_aggr, false);
					w->show_widget(w->m_ppec_guide_reactive_gain_ra, false);
					w->show_widget(w->m_ppec_guide_pred_gain_ra, false);
					w->show_widget(w->m_ppec_guide_period_ra, false);
					w->show_widget(w->m_mkgp_guide_reactive_gain_ra, false);
					w->show_widget(w->m_mkgp_guide_pred_gain_ra, false);
					w->show_widget(w->m_mkgp_guide_period_ra, false);
					w->show_widget(w->m_mkgp_guide_period2_ra, false);
				}
			} else if (client_match_item(&property->items[i], AGENT_GUIDER_CORRECTION_MODE_LINEAR_TREND_ITEM_NAME)) {
				if (property->items[i].sw.value) {
					w->m_ra_correction_mode = ImagerWindow::GUIDER_CORRECTION_LINEAR_TREND;
					w->set_text(w->m_guide_ra_param1_label, "Aggressiveness (%):");
					w->set_text(w->m_guide_ra_param2_label, "");
					w->show_widget(w->m_guide_ra_param1_label, true);
					w->show_widget(w->m_guide_ra_param2_label, false);

					w->show_widget(w->m_pi_guide_ra_aggr, false);
					w->show_widget(w->m_pi_guide_i_gain_ra, false);
					w->show_widget(w->m_hyst_guide_ra_aggr, false);
					w->show_widget(w->m_hyst_guide_hysteresis_ra, false);
					w->show_widget(w->m_lt_guide_ra_aggr, true);
					w->show_widget(w->m_ppec_guide_reactive_gain_ra, false);
					w->show_widget(w->m_ppec_guide_pred_gain_ra, false);
					w->show_widget(w->m_ppec_guide_period_ra, false);
					w->show_widget(w->m_mkgp_guide_reactive_gain_ra, false);
					w->show_widget(w->m_mkgp_guide_pred_gain_ra, false);
					w->show_widget(w->m_mkgp_guide_period_ra, false);
					w->show_widget(w->m_mkgp_guide_period2_ra, false);
				}
			} else if (client_match_item(&property->items[i], AGENT_GUIDER_CORRECTION_MODE_PPEC_ITEM_NAME)) {
				if (property->items[i].sw.value) {
					w->m_ra_correction_mode = ImagerWindow::GUIDER_CORRECTION_PPEC;
					w->set_text(w->m_guide_ra_param1_label, "Reactive/Prediction gain (%):");
					w->set_text(w->m_guide_ra_param2_label, "Worm period (s):");
					w->show_widget(w->m_guide_ra_param1_label, true);
					w->show_widget(w->m_guide_ra_param2_label, true);

					w->show_widget(w->m_pi_guide_ra_aggr, false);
					w->show_widget(w->m_pi_guide_i_gain_ra, false);
					w->show_widget(w->m_hyst_guide_ra_aggr, false);
					w->show_widget(w->m_hyst_guide_hysteresis_ra, false);
					w->show_widget(w->m_lt_guide_ra_aggr, false);
					w->show_widget(w->m_ppec_guide_reactive_gain_ra, true);
					w->show_widget(w->m_ppec_guide_pred_gain_ra, true);
					w->show_widget(w->m_ppec_guide_period_ra, true);
					w->show_widget(w->m_mkgp_guide_reactive_gain_ra, false);
					w->show_widget(w->m_mkgp_guide_pred_gain_ra, false);
					w->show_widget(w->m_mkgp_guide_period_ra, false);
					w->show_widget(w->m_mkgp_guide_period2_ra, false);
					w->set_text(w->m_guider_gp_model_header_label, "Predictive PEC:");
					w->set_tooltip(w->m_ppec_reset_button, "Reset learned Predictive PEC model");
					update_gp_model_state(w, properties.get(property->device, AGENT_GUIDER_STATS_PROPERTY_NAME), false);
				}
			} else if (client_match_item(&property->items[i], AGENT_GUIDER_CORRECTION_MODE_MKGP_ITEM_NAME)) {
				if (property->items[i].sw.value) {
					w->m_ra_correction_mode = ImagerWindow::GUIDER_CORRECTION_MKGP;
					w->set_text(w->m_guide_ra_param1_label, "Reactive/Prediction gain (%):");
					w->set_text(w->m_guide_ra_param2_label, "Worm / Second stage period (s):");
					w->show_widget(w->m_guide_ra_param1_label, true);
					w->show_widget(w->m_guide_ra_param2_label, true);

					w->show_widget(w->m_pi_guide_ra_aggr, false);
					w->show_widget(w->m_pi_guide_i_gain_ra, false);
					w->show_widget(w->m_hyst_guide_ra_aggr, false);
					w->show_widget(w->m_hyst_guide_hysteresis_ra, false);
					w->show_widget(w->m_lt_guide_ra_aggr, false);
					w->show_widget(w->m_ppec_guide_reactive_gain_ra, false);
					w->show_widget(w->m_ppec_guide_pred_gain_ra, false);
					w->show_widget(w->m_ppec_guide_period_ra, false);
					w->show_widget(w->m_mkgp_guide_reactive_gain_ra, true);
					w->show_widget(w->m_mkgp_guide_pred_gain_ra, true);
					w->show_widget(w->m_mkgp_guide_period_ra, true);
					w->show_widget(w->m_mkgp_guide_period2_ra, true);
					w->set_text(w->m_guider_gp_model_header_label, "Multi Kernel GP:");
					w->set_tooltip(w->m_ppec_reset_button, "Reset learned Multi Kernel GP model");
					update_gp_model_state(w, properties.get(property->device, AGENT_GUIDER_STATS_PROPERTY_NAME), true);
				}
			} else {
				if (property->items[i].sw.value) {
					w->m_ra_correction_mode = ImagerWindow::GUIDER_CORRECTION_UNKNOWN;
					w->show_widget(w->m_guide_ra_param1_label, false);
					w->show_widget(w->m_guide_ra_param2_label, false);

					w->show_widget(w->m_pi_guide_ra_aggr, false);
					w->show_widget(w->m_pi_guide_i_gain_ra, false);
					w->show_widget(w->m_hyst_guide_ra_aggr, false);
					w->show_widget(w->m_hyst_guide_hysteresis_ra, false);
					w->show_widget(w->m_lt_guide_ra_aggr, false);
					w->show_widget(w->m_ppec_guide_reactive_gain_ra, false);
					w->show_widget(w->m_ppec_guide_pred_gain_ra, false);
					w->show_widget(w->m_ppec_guide_period_ra, false);
					w->show_widget(w->m_mkgp_guide_reactive_gain_ra, false);
					w->show_widget(w->m_mkgp_guide_pred_gain_ra, false);
					w->show_widget(w->m_mkgp_guide_period_ra, false);
					w->show_widget(w->m_mkgp_guide_period2_ra, false);
				}
			}
		}
		/* Only Predictive PEC and Multi Kernel GP learn a model, the other modes have nothing to show. */
		bool gp_mode = w->m_ra_correction_mode == ImagerWindow::GUIDER_CORRECTION_PPEC || w->m_ra_correction_mode == ImagerWindow::GUIDER_CORRECTION_MKGP;
		w->show_widget(w->m_guider_gp_model_header_label, gp_mode);
		w->show_widget(w->m_guider_gp_learning_label, gp_mode);
		w->show_widget(w->m_ppec_reset_button, gp_mode);
		w->show_widget(w->m_guider_gp_period_caption_label, gp_mode);
		w->show_widget(w->m_guider_gp_period_label, gp_mode);
		w->show_widget(w->m_guider_gp_period2_label, w->m_ra_correction_mode == ImagerWindow::GUIDER_CORRECTION_MKGP);
		// Dec correction mode is not updated so check if it is selected to decide if I stack should be shown
		if (!strncmp(w->m_dec_correction_mode_select->currentData().toString().toUtf8().constData(), AGENT_GUIDER_CORRECTION_MODE_PI_ITEM_NAME, INDIGO_NAME_SIZE)) {
			show_i_stack = true;
		}
	} else if (client_match_property(property, AGENT_GUIDER_CORRECTION_MODE_DEC_PROPERTY_NAME)) {
		for (int i = 0; i < property->count; i++) {
			if (client_match_item(&property->items[i], AGENT_GUIDER_CORRECTION_MODE_PI_ITEM_NAME)) {
				if (property->items[i].sw.value) {
					w->m_dec_correction_mode = ImagerWindow::GUIDER_CORRECTION_PI;
					w->set_text(w->m_guide_dec_param1_label, "Aggressiveness (%):");
					w->set_text(w->m_guide_dec_param2_label, "Integral gain:");
					w->show_widget(w->m_guide_dec_param1_label, true);
					w->show_widget(w->m_guide_dec_param2_label, true);

					w->show_widget(w->m_pi_guide_dec_aggr, true);
					w->show_widget(w->m_pi_guide_i_gain_dec, true);
					w->show_widget(w->m_hyst_guide_dec_aggr, false);
					w->show_widget(w->m_hyst_guide_hysteresis_dec, false);
					w->show_widget(w->m_lt_guide_dec_aggr, false);
					w->show_widget(w->m_rswitch_guide_dec_aggr, false);
					w->show_widget(w->m_rswitch_fast_threshild, false);
					show_i_stack = true;
				}
			} else if (client_match_item(&property->items[i], AGENT_GUIDER_CORRECTION_MODE_HYSTERESIS_ITEM_NAME)) {
				if (property->items[i].sw.value) {
					w->m_dec_correction_mode = ImagerWindow::GUIDER_CORRECTION_HYSTERESIS;
					w->set_text(w->m_guide_dec_param1_label, "Aggressiveness (%):");
					w->set_text(w->m_guide_dec_param2_label, "Hysteresis (%):");
					w->show_widget(w->m_guide_dec_param1_label, true);
					w->show_widget(w->m_guide_dec_param2_label, true);

					w->show_widget(w->m_pi_guide_dec_aggr, false);
					w->show_widget(w->m_pi_guide_i_gain_dec, false);
					w->show_widget(w->m_hyst_guide_dec_aggr, true);
					w->show_widget(w->m_hyst_guide_hysteresis_dec, true);
					w->show_widget(w->m_lt_guide_dec_aggr, false);
					w->show_widget(w->m_rswitch_guide_dec_aggr, false);
					w->show_widget(w->m_rswitch_fast_threshild, false);
				}
			} else if (client_match_item(&property->items[i], AGENT_GUIDER_CORRECTION_MODE_LINEAR_TREND_ITEM_NAME)) {
				if (property->items[i].sw.value) {
					w->m_dec_correction_mode = ImagerWindow::GUIDER_CORRECTION_LINEAR_TREND;
					w->set_text(w->m_guide_dec_param1_label, "Aggressiveness (%):");
					w->set_text(w->m_guide_dec_param2_label, "");
					w->show_widget(w->m_guide_dec_param1_label, true);
					w->show_widget(w->m_guide_dec_param2_label, false);

					w->show_widget(w->m_pi_guide_dec_aggr, false);
					w->show_widget(w->m_pi_guide_i_gain_dec, false);
					w->show_widget(w->m_hyst_guide_dec_aggr, false);
					w->show_widget(w->m_hyst_guide_hysteresis_dec, false);
					w->show_widget(w->m_lt_guide_dec_aggr, true);
					w->show_widget(w->m_rswitch_guide_dec_aggr, false);
					w->show_widget(w->m_rswitch_fast_threshild, false);
				}
			} else if (client_match_item(&property->items[i], AGENT_GUIDER_CORRECTION_MODE_RESIST_SWITCH_ITEM_NAME)) {
				if (property->items[i].sw.value) {
					w->m_dec_correction_mode = ImagerWindow::GUIDER_CORRECTION_RESIST_SWITCH;
					w->set_text(w->m_guide_dec_param1_label, "Aggressiveness (%):");
					w->set_text(w->m_guide_dec_param2_label, "Fast-switch threshold (px):");
					w->show_widget(w->m_guide_dec_param1_label, true);
					w->show_widget(w->m_guide_dec_param2_label, true);

					w->show_widget(w->m_pi_guide_dec_aggr, false);
					w->show_widget(w->m_pi_guide_i_gain_dec, false);
					w->show_widget(w->m_hyst_guide_dec_aggr, false);
					w->show_widget(w->m_hyst_guide_hysteresis_dec, false);
					w->show_widget(w->m_lt_guide_dec_aggr, false);
					w->show_widget(w->m_rswitch_guide_dec_aggr, true);
					w->show_widget(w->m_rswitch_fast_threshild, true);
				}
			} else {
				if (property->items[i].sw.value) {
					w->m_dec_correction_mode = ImagerWindow::GUIDER_CORRECTION_UNKNOWN;
					w->show_widget(w->m_guide_dec_param1_label, false);
					w->show_widget(w->m_guide_dec_param2_label, false);

					w->show_widget(w->m_pi_guide_dec_aggr, false);
					w->show_widget(w->m_pi_guide_i_gain_dec, false);
					w->show_widget(w->m_hyst_guide_dec_aggr, false);
					w->show_widget(w->m_hyst_guide_hysteresis_dec, false);
					w->show_widget(w->m_lt_guide_dec_aggr, false);
					w->show_widget(w->m_rswitch_guide_dec_aggr, false);
					w->show_widget(w->m_rswitch_fast_threshild, false);
				}
			}
		}
		// RA correction mode is not updated so check if it is selected to decide if I stack should be shown
		if (!strncmp(w->m_ra_correction_mode_select->currentData().toString().toUtf8().constData(), AGENT_GUIDER_CORRECTION_MODE_PI_ITEM_NAME, INDIGO_NAME_SIZE)) {
			show_i_stack = true;
		}
	}
	if (show_i_stack) {
		w->show_widget(w->m_pi_i_stack_label, true);
		w->show_widget(w->m_guide_is, true);
	} else {
		w->show_widget(w->m_pi_i_stack_label, false);
		w->show_widget(w->m_guide_is, false);
	}
}

void update_agent_imager_batch_property(ImagerWindow *w, indigo_property *property) {
	indigo_debug("Set %s", property->name);
	for (int i = 0; i < property->count; i++) {
		indigo_debug("Set %s = %f", property->items[i].name, property->items[i].number.value);
		if (client_match_item(&property->items[i], AGENT_IMAGER_BATCH_EXPOSURE_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_exposure_time);
			w->m_fn_ctx.exposure_time = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_IMAGER_BATCH_DELAY_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_exposure_delay);
		} else if (client_match_item(&property->items[i], AGENT_IMAGER_BATCH_COUNT_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_frame_count);
		}
	}
}

void update_agent_imager_meridian_flip_label(ImagerWindow *w, indigo_property *property) {
	indigo_debug("Set %s", property->name);
	indigo_property *features_p = nullptr;
	indigo_property *batch_p = nullptr;
	indigo_property *flipper_state_p = nullptr;
	char selected_agent[INDIGO_NAME_SIZE] = {0};

	if (!strcmp(property->name, AGENT_PROCESS_FEATURES_PROPERTY_NAME)) {
		w->get_selected_scripting_agent(selected_agent);
		features_p = property;
		batch_p = properties.get(property->device, AGENT_IMAGER_BATCH_PROPERTY_NAME);
		flipper_state_p = properties.get(selected_agent, "FLIPPER_STATE");
	} else if (!strcmp(property->name, AGENT_IMAGER_BATCH_PROPERTY_NAME)) {
		w->get_selected_scripting_agent(selected_agent);
		features_p = properties.get(property->device, AGENT_PROCESS_FEATURES_PROPERTY_NAME);
		batch_p = property;
		flipper_state_p = properties.get(selected_agent, "FLIPPER_STATE");
	} else if (!strcmp(property->name, "FLIPPER_STATE")) {
		w->get_selected_imager_agent(selected_agent);
		flipper_state_p = property;
		features_p = properties.get(selected_agent, AGENT_PROCESS_FEATURES_PROPERTY_NAME);
		batch_p = properties.get(selected_agent, AGENT_IMAGER_BATCH_PROPERTY_NAME);
	}

	double flip_time = 0;
	if (batch_p) {
		for (int i = 0; i < batch_p->count; i++) {
			if (client_match_item(&batch_p->items[i], AGENT_IMAGER_BATCH_PAUSE_AFTER_TRANSIT_ITEM_NAME)) {
				flip_time = batch_p->items[i].number.value;
				break;
			}
		}
	}

	bool flip_enabled = false;
	if (features_p) {
		for (int i = 0; i < features_p->count; i++) {
			if (client_match_item(&features_p->items[i], AGENT_PAUSE_PROCESS_AFTER_TRANSIT_ITEM_NAME)) {
				flip_enabled = features_p->items[i].sw.value;
				break;
			}
		}
	}

	flip_enabled = flip_enabled && flipper_state_p != nullptr;

	char message[100];
	get_flip_string(flip_enabled, flip_time, message);
	w->set_text(w->m_mount_meridian_flip_label, message);
}

void define_ccd_exposure_property(ImagerWindow *w, indigo_property *property) {
	indigo_debug("Set %s.%s", property->device, property->name);
	double preview_time = w->m_preview_exposure_time->value();
	for (int i = 0; i < property->count; i++) {
		indigo_debug("Set %s = %f", property->items[i].name, property->items[i].number.value);
		if (client_match_item(&property->items[i], CCD_EXPOSURE_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_preview_exposure_time);
			SequenceItemModel::instance().setNumericRange(SC_CAPTURE_BATCH, 1, property->items[i].number.min, property->items[i].number.max);
			SequenceItemModel::instance().setNumericIncrement(SC_CAPTURE_BATCH, 1, property->items[i].number.step);
		}
	}
	w->set_spinbox_value(w->m_preview_exposure_time, preview_time);
}


void update_ccd_frame_property(ImagerWindow *w, indigo_property *property, bool is_define = false) {
	indigo_debug("Set %s", property->name);
	int x_min=0, y_min=0, w_min=0, h_min=0;
	int x_max=1000, y_max=1000, w_max=1000, h_max=1000;
	int x_step = 1, y_step = 1, w_step = 1, h_step = 1;
	for (int i = 0; i < property->count; i++) {
		indigo_debug("Set %s = %f", property->items[i].name, property->items[i].number.value);
		if (client_match_item(&property->items[i], CCD_FRAME_LEFT_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_roi_x);
			x_min = (int)property->items[i].number.min;
			x_max = (int)property->items[i].number.max;
			x_step = (int)property->items[i].number.step;
		} else if (client_match_item(&property->items[i], CCD_FRAME_TOP_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_roi_y);
			y_min = (int)property->items[i].number.min;
			y_max = (int)property->items[i].number.max;
			y_step = (int)property->items[i].number.step;
		} else if (client_match_item(&property->items[i], CCD_FRAME_WIDTH_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_roi_w);
			w_min = (int)property->items[i].number.min;
			w_max = (int)property->items[i].number.max;
			w_step = (int)property->items[i].number.step;
			w->m_fn_ctx.roi_w = (int)property->items[i].number.value;
		} else if (client_match_item(&property->items[i], CCD_FRAME_HEIGHT_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_roi_h);
			h_min = (int)property->items[i].number.min;
			h_max = (int)property->items[i].number.max;
			h_step = (int)property->items[i].number.step;
			w->m_fn_ctx.roi_h = (int)property->items[i].number.value;
		}
	}
	if (is_define) {
		// Do not set range as this may chnage the ROI if camera is changed.
		// Set only the increment and the default value

		//SequenceItemModel::instance().setNumericRange(SC_SET_FRAME, 0, x_min, x_max);  // Left
		SequenceItemModel::instance().setNumericIncrement(SC_SET_FRAME, 0, x_step);
		SequenceItemModel::instance().setNumericDefaultValue(SC_SET_FRAME, 0, x_min);

		//SequenceItemModel::instance().setNumericRange(SC_SET_FRAME, 1, y_min, y_max);  // Top
		SequenceItemModel::instance().setNumericIncrement(SC_SET_FRAME, 1, y_step);
		SequenceItemModel::instance().setNumericDefaultValue(SC_SET_FRAME, 1, y_min);

		//SequenceItemModel::instance().setNumericRange(SC_SET_FRAME, 2, w_min, w_max);  // Width
		SequenceItemModel::instance().setNumericIncrement(SC_SET_FRAME, 2, w_step);
		SequenceItemModel::instance().setNumericDefaultValue(SC_SET_FRAME, 2, w_max);

		//SequenceItemModel::instance().setNumericRange(SC_SET_FRAME, 3, h_min, h_max);  // Height
		SequenceItemModel::instance().setNumericIncrement(SC_SET_FRAME, 3, h_step);
		SequenceItemModel::instance().setNumericDefaultValue(SC_SET_FRAME, 3, h_max);
	}
}


/* the process of the agent is paused, or pauses when its exposure ends */
static bool agent_paused(indigo_property *pause_p) {
	for (int i = 0; pause_p && i < pause_p->count; i++) {
		if (client_match_item(&pause_p->items[i], AGENT_PAUSE_PROCESS_WAIT_ITEM_NAME) ||
		    client_match_item(&pause_p->items[i], AGENT_PAUSE_PROCESS_ITEM_NAME)) {
			if (pause_p->items[i].sw.value) return true;
		}
	}
	return false;
}

static void update_agent_imager_pause_process_property(ImagerWindow *w, indigo_property *property, QPushButton* pause_button) {
	indigo_debug("Set %s.%s -> state %d", property->device, property->name, property->state);
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_PAUSE_PROCESS_WAIT_ITEM_NAME)) {
			if(property->state == INDIGO_BUSY_STATE && property->items[i].sw.value) {
				w->set_text(pause_button, "Resume");
				set_busy(pause_button);
			} else {
				w->set_text(pause_button, "Pause");
				set_ok(pause_button);
			}
		}
	}
}

void update_agent_imager_stats_property(ImagerWindow *w, indigo_property *property) {
	double exp_elapsed = 0, exp_remaining = 0, exp_time = 1;
	static ExposureProgress exposure_progress;
	double drift_x, drift_y;
	int frames_complete = 0, frames_total = 0, batches_complete = 0, batches_total = 0, batch_index = 0;
	static bool exposure_running = false;
	static bool focusing_running = false;
	static bool preview_running = false;
	static int prev_frame = -1;
	static int prev_exposure_frame = -1;
	static double best_hfd = 0, best_contrast = 0, best_bahtinov = 0;
	double FWHM = 0, HFD = 0, contrast = 0, bahtinov = 0;
	int phase = INDIGO_IMAGER_PHASE_IDLE;

	indigo_item *exposure_item = properties.get_item(property->device, AGENT_IMAGER_BATCH_PROPERTY_NAME, AGENT_IMAGER_BATCH_EXPOSURE_ITEM_NAME);
	if (exposure_item) exp_time = exposure_item->number.target;

	indigo_property *stats_p;
	indigo_property *start_p;
	if (!strcmp(property->name, AGENT_IMAGER_STATS_PROPERTY_NAME)) {
		stats_p = property;
		start_p = properties.get(property->device, AGENT_START_PROCESS_PROPERTY_NAME);
	} else {
		stats_p = properties.get(property->device, AGENT_IMAGER_STATS_PROPERTY_NAME);
		start_p = property;
	}

	if (stats_p == nullptr || start_p == nullptr) return;

	for (int i = 0; i < start_p->count; i++) {
		if (!strcmp(start_p->items[i].name, AGENT_IMAGER_CLEAR_SELECTION_ITEM_NAME)) {
			w->m_has_clear_focuser_selection = true;
		}
	}

	if (start_p && start_p->state == INDIGO_BUSY_STATE ) {
		bool paused = false;
		for (int i = 0; i < start_p->count; i++) {
			if (!strcmp(start_p->items[i].name, AGENT_IMAGER_START_EXPOSURE_ITEM_NAME)) {
				/* a paused batch still runs for the buttons, its Stop button aborts it, but the frames taken
				   during the pause, like those of a solver, are not frames of the batch */
				paused = agent_paused(properties.get(property->device, AGENT_PAUSE_PROCESS_PROPERTY_NAME));
				exposure_running = start_p->items[i].sw.value;
			} else if (!strcmp(start_p->items[i].name, AGENT_IMAGER_START_FOCUSING_ITEM_NAME)) {
				focusing_running = start_p->items[i].sw.value;
			} else if (!strcmp(start_p->items[i].name, AGENT_IMAGER_START_PREVIEW_ITEM_NAME)) {
				preview_running = start_p->items[i].sw.value;
			}
		}
		w->m_batch_running = exposure_running && !paused;
	} else {
		w->m_batch_running = false;
	}

	w->m_max_focus_stars = 3; // if the server does not have MAX_STARS_TO_USE item show all selections

	for (int i = 0; i < stats_p->count; i++) {
		if (client_match_item(&stats_p->items[i], AGENT_IMAGER_STATS_FWHM_ITEM_NAME)) {
			 FWHM = stats_p->items[i].number.value;
			 char fwhm_str[50];
			 snprintf(fwhm_str, 50, "%.2f", FWHM);
			 w->set_text(w->m_FWHM_label, fwhm_str);
		} else if (client_match_item(&stats_p->items[i], AGENT_IMAGER_STATS_HFD_ITEM_NAME)) {
			 HFD = stats_p->items[i].number.value;
			 char hfd_str[50];
			 snprintf(hfd_str, 50, "%.2f / %.2f", HFD, best_hfd);
			 w->set_text(w->m_HFD_label, hfd_str);
		} else if (client_match_item(&stats_p->items[i], AGENT_IMAGER_STATS_BAHTINOV_ITEM_NAME)) {
			bahtinov = stats_p->items[i].number.value;
			char bahtinov_str[50];
			snprintf(bahtinov_str, 50, "%.2f / %.2f", bahtinov, best_bahtinov);
			w->set_text(w->m_bahtinov_label, bahtinov_str);
		} else if (client_match_item(&stats_p->items[i], AGENT_IMAGER_STATS_PEAK_ITEM_NAME)) {
			int peak = (int)stats_p->items[i].number.value;
			char peak_str[50];
			snprintf(peak_str, 50, "%d", peak);
			w->set_text(w->m_peak_label, peak_str);
		} else if (client_match_item(&stats_p->items[i], AGENT_IMAGER_STATS_RMS_CONTRAST_ITEM_NAME)) {
			contrast = stats_p->items[i].number.value;
			char contrast_str[50];
			snprintf(contrast_str, 50, "%.4f / %.4f", contrast * 100, best_contrast * 100);
			w->set_text(w->m_contrast_label, contrast_str);
		} else if (client_match_item(&stats_p->items[i], AGENT_IMAGER_STATS_DRIFT_X_ITEM_NAME)) {
			drift_x = stats_p->items[i].number.value;
		} else if (client_match_item(&stats_p->items[i], AGENT_IMAGER_STATS_DRIFT_Y_ITEM_NAME)) {
			drift_y = stats_p->items[i].number.value;
		} else if (client_match_item(&stats_p->items[i], AGENT_IMAGER_STATS_EXPOSURE_ITEM_NAME)) {
			exp_remaining = stats_p->items[i].number.value;
		} else if (client_match_item(&stats_p->items[i], AGENT_IMAGER_STATS_FRAME_ITEM_NAME)) {
			frames_complete = (int)stats_p->items[i].number.value;
		} else if (client_match_item(&stats_p->items[i], AGENT_IMAGER_STATS_FRAMES_ITEM_NAME)) {
			frames_total = (int)stats_p->items[i].number.value;
		} else if (client_match_item(&stats_p->items[i], AGENT_IMAGER_STATS_BATCH_ITEM_NAME)) {
			batches_complete = (int)stats_p->items[i].number.value;
		} else if (client_match_item(&stats_p->items[i], AGENT_IMAGER_STATS_BATCHES_ITEM_NAME)) {
			batches_total = (int)stats_p->items[i].number.value;
		} else if (client_match_item(&stats_p->items[i], AGENT_IMAGER_STATS_BATCH_INDEX_ITEM_NAME)) {
			batch_index = (int)stats_p->items[i].number.value;
		} else if (client_match_item(&stats_p->items[i], AGENT_IMAGER_STATS_PHASE_ITEM_NAME)) {
			phase = (int)stats_p->items[i].number.value;
		} else if (client_match_item(&stats_p->items[i], AGENT_IMAGER_STATS_MAX_STARS_TO_USE_ITEM_NAME)) {
			w->m_max_focus_stars = stats_p->items[i].number.value;
			if (w->m_tools_tabbar->currentIndex() == FOCUSER_TAB) {
				w->on_tab_changed(w->m_tools_tabbar->currentIndex());
			}
		}
	}
	char drift_str[50];
	snprintf(drift_str, 50, "%+.2f, %+.2f", drift_x, drift_y);
	w->set_text(w->m_drift_label, drift_str);
	exp_elapsed = exposure_progress.elapsed(phase, frames_complete, exp_time, exp_remaining);
	/* make progress bar move undetermined if not in these states */
	if (
		phase != INDIGO_IMAGER_PHASE_IDLE &&
		phase != INDIGO_IMAGER_PHASE_CAPTURING &&
		phase != INDIGO_IMAGER_PHASE_FOCUSING &&
		phase != INDIGO_IMAGER_PHASE_WAITING
	) {
		exp_time = 0;
	}
	if (exposure_running) {
		w->set_widget_state(w->m_preview_button, INDIGO_OK_STATE);
		w->set_widget_state(w->m_focusing_button, INDIGO_OK_STATE);
		w->set_widget_state(w->m_focusing_preview_button, INDIGO_OK_STATE);
		if (start_p->state == INDIGO_BUSY_STATE) {
			// Reset stack at the start of every batch (first start: prev==-1; new batch in sequence: prev>0).
			if (frames_complete == 0 && prev_exposure_frame != 0) {
				w->reset_live_stack();
			}
			prev_exposure_frame = frames_complete;
			//w->m_sequence_editor->on_set_current_batch(batch_index);
			w->m_exposure_button->setIcon(QIcon(":resource/stop.png"));
			w->set_enabled(w->m_exposure_button, true);
			w->set_enabled(w->m_seq_start_button, true);
			w->set_enabled(w->m_preview_button, false);
			w->set_enabled(w->m_focusing_button, false);
			w->set_enabled(w->m_focusing_preview_button, false);
			w->m_exposure_progress->setRange(0, exp_time);
			w->m_exposure_progress->setValue(exp_elapsed);
			w->m_exposure_progress->setFormat("Exposure: %v of %m seconds elapsed...");
			w->m_seq_exposure_progress->setRange(0, exp_time);
			w->m_seq_exposure_progress->setValue(exp_elapsed);
			w->m_seq_exposure_progress->setFormat("Exposure: %v of %m seconds elapsed...");
			if (frames_total < 0) {
				w->m_process_progress->setRange(0, frames_complete);
				w->m_process_progress->setValue(frames_complete - 1);
				w->m_process_progress->setFormat("Batch: exposure %v complete...");
				w->m_seq_batch_progress->setRange(0, frames_complete);
				w->m_seq_batch_progress->setValue(frames_complete - 1);
				w->m_seq_batch_progress->setFormat("Batch: exposure %v complete...");
			} else {
				w->m_process_progress->setRange(0, frames_total);
				w->m_process_progress->setValue(frames_complete - 1);
				w->m_process_progress->setFormat("Batch: exposure %v of %m complete...");
				w->m_seq_batch_progress->setRange(0, frames_total);
				w->m_seq_batch_progress->setValue(frames_complete - 1);
				w->m_seq_batch_progress->setFormat("Batch: exposure %v of %m complete...");
			}
			indigo_debug("frames total = %d", frames_total);
		} else if (start_p->state == INDIGO_OK_STATE) {
			//w->m_sequence_editor->on_set_current_batch(0);
			w->m_exposure_button->setIcon(QIcon(":resource/record.png"));
			w->set_enabled(w->m_exposure_button, true);
			w->set_enabled(w->m_seq_start_button, true);
			w->set_enabled(w->m_preview_button, true);
			w->set_enabled(w->m_focusing_button, true);
			w->set_enabled(w->m_focusing_preview_button, true);
			w->m_exposure_progress->setRange(0, 100);
			w->m_exposure_progress->setValue(100);
			w->m_exposure_progress->setFormat("Exposure: Complete");
			w->m_seq_exposure_progress->setRange(0, 100);
			w->m_seq_exposure_progress->setValue(100);
			w->m_seq_exposure_progress->setFormat("Exposure: Complete");
			w->m_process_progress->setRange(0, 100);
			w->m_process_progress->setValue(100);
			w->m_process_progress->setFormat("Batch: Complete");
			w->m_seq_batch_progress->setRange(0, 100);
			w->m_seq_batch_progress->setValue(100);
			w->m_seq_batch_progress->setFormat("Batch: Complete");
			exposure_running = false;
		} else {
			//w->m_sequence_editor->on_set_current_batch(0);
			w->m_exposure_button->setIcon(QIcon(":resource/record.png"));
			w->set_enabled(w->m_exposure_button, true);
			w->set_enabled(w->m_seq_start_button, true);
			w->set_enabled(w->m_preview_button, true);
			w->set_enabled(w->m_focusing_button, true);
			w->set_enabled(w->m_focusing_preview_button, true);
			w->m_exposure_progress->setRange(0, 1);
			w->m_exposure_progress->setValue(0);
			w->m_exposure_progress->setFormat("Exposure: Aborted");
			w->m_seq_exposure_progress->setRange(0, 1);
			w->m_seq_exposure_progress->setValue(0);
			w->m_seq_exposure_progress->setFormat("Exposure: Aborted");
			w->m_process_progress->setRange(0, frames_total);
			w->m_process_progress->setValue(frames_complete - 1);
			w->m_seq_batch_progress->setRange(0, frames_total);
			w->m_seq_batch_progress->setValue(frames_complete - 1);
			if (frames_total < 0) {
				w->m_process_progress->setFormat("Batch: exposure %v complete");
				w->m_seq_batch_progress->setFormat("Batch: exposure %v complete");
			} else {
				w->m_process_progress->setFormat("Batch: exposure %v of %m complete");
				w->m_seq_batch_progress->setFormat("Batch: exposure %v of %m complete");
			}
			exposure_running = false;
		}
	} else if (focusing_running || preview_running) {
		if (frames_complete != prev_frame) {
			if (frames_complete == 0) {
				w->m_focus_hfd_data.clear();
				w->m_focus_contrast_data.clear();
				w->m_focus_bahtinov_data.clear();
				best_hfd = 0;
				best_contrast = 0;
				best_bahtinov = 0;
			}
			if (HFD != 0) {
				w->m_focus_hfd_data.append(HFD);
				if (HFD < best_hfd || best_hfd == 0) best_hfd = HFD;
			}
			if (w->m_focus_hfd_data.size() > 100) w->m_focus_hfd_data.removeFirst();

			if (bahtinov != 0) {
				w->m_focus_bahtinov_data.append(bahtinov);
				if(fabs(bahtinov) < fabs(best_bahtinov) || best_bahtinov == 0) best_bahtinov = bahtinov;
			}
			if (w->m_focus_bahtinov_data.size() > 100) w->m_focus_bahtinov_data.removeFirst();

			if (contrast != 0) {
				w->m_focus_contrast_data.append(contrast * 100);
				if (contrast > best_contrast) best_contrast = contrast;
			}
			if (w->m_focus_contrast_data.size() > 100) w->m_focus_contrast_data.removeFirst();

			//w->m_focus_display_data = &w->m_focus_contrast_data;
			if (w->m_focus_display_data && !w->m_focus_display_data->empty()) {
				double max = *std::max_element(w->m_focus_display_data->constBegin(), w->m_focus_display_data->constEnd());
				double min = *std::min_element(w->m_focus_display_data->constBegin(), w->m_focus_display_data->constEnd());
				if (max == min) {
					max = max + 0.3;
					min = min - 0.3;
				}
				double margin = (max - min) * 0.05;
				w->m_focus_graph->set_yaxis_range(min - margin, max + margin);
				w->m_focus_graph->redraw_data(*(w->m_focus_display_data));
			}
			prev_frame = frames_complete;
		}
		w->set_widget_state(w->m_preview_button, INDIGO_OK_STATE);
		w->set_widget_state(w->m_exposure_button, INDIGO_OK_STATE);
		w->set_widget_state(w->m_focusing_preview_button, INDIGO_OK_STATE);
		if (start_p->state == INDIGO_BUSY_STATE) {
			w->set_enabled(w->m_preview_button, false);
			w->set_enabled(w->m_exposure_button, false);
			w->set_enabled(w->m_seq_start_button, false);
			w->set_enabled(w->m_focusing_button, true);
			w->set_enabled(w->m_focusing_preview_button, false);
			w->m_focusing_progress->setRange(0, exp_time);
			w->m_focusing_progress->setValue(exp_elapsed);
			w->m_focusing_progress->setFormat("Focusing: %v of %m seconds elapsed...");
		} else if(start_p->state == INDIGO_OK_STATE) {
			w->set_enabled(w->m_preview_button, true);
			w->set_enabled(w->m_exposure_button, true);
			w->set_enabled(w->m_seq_start_button, true);
			w->set_enabled(w->m_focusing_button, true);
			w->set_enabled(w->m_focusing_preview_button, true);
			w->m_focusing_progress->setRange(0, 100);
			w->m_focusing_progress->setValue(100);
			w->m_focusing_progress->setFormat("Focusing: Complete");
			focusing_running = false;
			preview_running = false;
		} else {
			w->set_enabled(w->m_preview_button, true);
			w->set_enabled(w->m_exposure_button, true);
			w->set_enabled(w->m_seq_start_button, true);
			w->set_enabled(w->m_focusing_button, true);
			w->set_enabled(w->m_focusing_preview_button, true);
			w->m_focusing_progress->setRange(0, 1);
			w->m_focusing_progress->setValue(0);
			w->m_focusing_progress->setFormat("Focusing: Stopped");
			focusing_running = false;
			preview_running = false;
		}
	} else {
		w->m_exposure_button->setIcon(QIcon(":resource/record.png"));
		w->set_enabled(w->m_preview_button, true);
		w->set_enabled(w->m_exposure_button, true);
		w->set_enabled(w->m_seq_start_button, true);
		w->set_enabled(w->m_focusing_button, true);
		w->set_enabled(w->m_focusing_preview_button, true);
		focusing_running = false;
		preview_running = false;
		exposure_running = false;
		prev_exposure_frame = -1; // allow detection of next batch start
	}

	if (property == start_p) {
		w->set_widget_state(w->m_exposure_button, start_p->state);
		w->set_widget_state(w->m_focusing_button, start_p->state);
	}
}

void update_ccd_local_mode(ImagerWindow *w, indigo_property *property) {
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], CCD_LOCAL_MODE_OBJECT_ITEM_NAME)) {
			w->m_remote_object_name = QString(property->items[i].text.value);
		}
	}
}

void update_ccd_exposure(ImagerWindow *w, indigo_property *property) {
	double exp_elapsed, exp_time = 1;

	if (property->state == INDIGO_BUSY_STATE) {
		for (int i = 0; i < property->count; i++) {
			if (client_match_item(&property->items[i], CCD_EXPOSURE_ITEM_NAME)) {
				exp_time = property->items[i].number.target;
				exp_elapsed = exp_time - property->items[i].number.value;
			}
		}
		w->m_preview_button->setIcon(QIcon(":resource/stop.png"));
		w->m_focusing_preview_button->setIcon(QIcon(":resource/stop.png"));
		w->set_enabled(w->m_exposure_button, false);
		w->set_enabled(w->m_seq_start_button, false);
		w->set_enabled(w->m_focusing_button, false);
		w->m_exposure_progress->setRange(0, exp_time);
		w->m_exposure_progress->setValue(exp_elapsed);
		w->m_exposure_progress->setFormat("Preview: %v of %m seconds elapsed...");
		w->m_process_progress->setRange(0, 1);
		w->m_process_progress->setValue(0);
		w->m_process_progress->setFormat("Preview in progress...");
	} else if(property->state == INDIGO_OK_STATE) {
		w->m_preview_button->setIcon(QIcon(":resource/play.png"));
		w->m_focusing_preview_button->setIcon(QIcon(":resource/play.png"));
		w->set_enabled(w->m_exposure_button, true);
		w->set_enabled(w->m_seq_start_button, true);
		w->set_enabled(w->m_focusing_button, true);
		w->m_exposure_progress->setRange(0, 100);
		w->m_exposure_progress->setValue(100);
		w->m_process_progress->setRange(0,100);
		w->m_process_progress->setValue(100);
		w->m_exposure_progress->setFormat("Preview: Complete");
		w->m_process_progress->setFormat("Process: Complete");
	} else {
		w->m_preview_button->setIcon(QIcon(":resource/play.png"));
		w->m_focusing_preview_button->setIcon(QIcon(":resource/play.png"));
		w->set_enabled(w->m_exposure_button, true);
		w->set_enabled(w->m_seq_start_button, true);
		w->set_enabled(w->m_focusing_button, true);
		w->m_exposure_progress->setRange(0, 1);
		w->m_exposure_progress->setValue(0);
		w->m_process_progress->setRange(0, 1);
		w->m_process_progress->setValue(0);
		w->m_exposure_progress->setFormat("Exposure: Aborted");
		w->m_process_progress->setFormat("Process: Aborted");
	}
	w->set_widget_state(w->m_focusing_preview_button, property->state);
	w->set_widget_state(w->m_preview_button, property->state);
}

// the name of the sequence in the AinSequence script of the agent, a null string when there is none
static QString ain_sequence_name(const char *agent) {
	char script_name[INDIGO_NAME_SIZE] = {0};
	for (int i = 0; i < 32; i++) {
		snprintf(script_name, sizeof(script_name), AGENT_SCRIPTING_SCRIPT_PROPERTY_NAME, i);
		indigo_property *p = properties.get((char *)agent, script_name);
		if (!p || strcmp(p->label, AIN_SEQUENCE_NAME)) continue;
		for (int j = 0; j < p->count; j++) {
			if (!client_match_item(&p->items[j], AGENT_SCRIPTING_SCRIPT_ITEM_NAME)) continue;
			static const QRegularExpression constructor(R"re(new\s+Sequence\s*\(\s*(?:"((?:[^"\\]|\\.)*)"|'((?:[^'\\]|\\.)*)')?\s*\))re");
			QRegularExpressionMatch match = constructor.match(QString(indigo_get_text_item_value(&p->items[j])));
			if (!match.hasMatch()) return QString();
			QString name = match.captured(1).isNull() ? match.captured(2) : match.captured(1);
			name.replace(QRegularExpression(R"(\\(.))"), "\\1");
			return name.isNull() ? QString("") : name;
		}
	}
	return QString();
}

// whether the sequence of the Scripting Agent is the one of the Sequence tab and not one
// run by another client, like a task of the Scheduler Agent
static bool is_ain_sequence(const char *agent) {
	indigo_property *name_p = properties.get((char *)agent, "SEQUENCE_NAME");
	if (!name_p || name_p->count < 1) {
		// a Sequencer.js without the name: every sequence is shown, as before
		return true;
	}
	QString ain_name = ain_sequence_name(agent);
	return !ain_name.isNull() && ain_name == QString(indigo_get_text_item_value(&name_p->items[0]));
}

void update_scripting_sequence_state(ImagerWindow *w, indigo_property *property) {
	if (!strcmp(property->name, "SEQUENCE_NAME")) {
		// Sequencer.js sends the state of a new run before its name: show the run once it is known
		indigo_property *state_p = properties.get(property->device, "SEQUENCE_STATE");
		if (!state_p) return;
		if (is_ain_sequence(property->device)) {
			update_scripting_sequence_state(w, state_p);
			indigo_property *step_state_p = properties.get(property->device, "SEQUENCE_STEP_STATE");
			if (step_state_p) update_scripting_sequence_state(w, step_state_p);
		} else {
			// another sequence runs or ran last: its start may have been taken for the sequence of the tab
			emit w->m_sequence_editor2->enable(true);
			emit w->m_sequence_editor2->setSequenceIdle();
			w->set_widget_state(w->m_seq_start_button, INDIGO_OK_STATE);
			w->m_seq_start_button->setIcon(QIcon(":resource/record.png"));
			w->set_text(w->m_imager_status_label, "<img src=\":resource/led-grey.png\"> Idle");
			w->m_seq_exposure_progress->setRange(0, 1);
			w->m_seq_exposure_progress->setValue(0);
			w->m_seq_exposure_progress->setFormat("Exposure: Idle");
			w->m_seq_batch_progress->setRange(0, 1);
			w->m_seq_batch_progress->setValue(0);
			w->m_seq_batch_progress->setFormat("Process: Idle");
			w->m_seq_sequence_progress->setRange(0, 100);
			w->m_seq_sequence_progress->setValue(0);
			w->m_seq_sequence_progress->setFormat("Sequence: Idle");
			w->on_recalculate_exposure();
		}
		return;
	}
	if (!is_ain_sequence(property->device)) {
		return;
	}

	if (!strcmp(property->name, "SEQUENCE_STATE")) {
		int sequence_step = -1;
		int progress = 0;
		int progress_total = 0;
		double exposure_elapsed = 0;
		double exposure_total = 0;
		for (int i = 0; i < property->count; i++) {
			if (client_match_item(&property->items[i], "STEP")) {
				sequence_step = (int)property->items[i].number.value;
			}
			if (client_match_item(&property->items[i], "PROGRESS")) {
				progress = (int)property->items[i].number.value;
			}
			if (client_match_item(&property->items[i], "PROGRESS_TOTAL")) {
				progress_total = (int)property->items[i].number.value;
			}
			if (client_match_item(&property->items[i], "EXPOSURE")) {
				exposure_elapsed = property->items[i].number.value / 3600.0;
			}
			if (client_match_item(&property->items[i], "EXPOSURE_TOTAL")) {
				exposure_total = property->items[i].number.value / 3600.0;
			}
		}

		int executed_index = w->m_sequence_editor2->getItemIndexByExecutedStep(sequence_step);

		// Only alter the editor when the local step count matches the server's.
		indigo_property *step_state_p = properties.get(property->device, "SEQUENCE_STEP_STATE");
		bool steps_match = (step_state_p == nullptr || step_state_p->count == w->m_sequence_editor2->executedItemCount());

		int complete = (progress_total != 0) ? (int)((double)progress / progress_total * 100 + 0.5) : 0;
		w->m_seq_sequence_progress->setRange(0, 100);

		if (executed_index >= 0 && property->state == INDIGO_BUSY_STATE) {
			if (steps_match) w->m_sequence_editor2->enable(false);
			if (executed_index == 0 && progress == 0) {
				w->m_seq_exposure_progress->setRange(0, 1);
				w->m_seq_exposure_progress->setValue(0);
				w->m_seq_exposure_progress->setFormat("Exposure: Idle");
				w->m_seq_batch_progress->setRange(0, 1);
				w->m_seq_batch_progress->setValue(0);
				w->m_seq_batch_progress->setFormat("Process: Idle");
				w->m_seq_sequence_progress->setValue(0);
				w->m_seq_sequence_progress->setFormat("Sequence: Idle");
			}

			w->set_text(
				w->m_seq_esimated_duration, QString("Total exposure: ") +
				QString(indigo_dtos(exposure_total, "%02d:%02d:%02.0f")) +
				QString("    (") + QString(indigo_dtos(exposure_total - exposure_elapsed, "%02d:%02d:%02.0f")) +
				QString(" remaining)")
			);

			w->set_widget_state(w->m_seq_start_button, INDIGO_BUSY_STATE);
			w->m_seq_start_button->setIcon(QIcon(":resource/stop.png"));

			if (steps_match) {
				w->m_sequence_editor2->scrollToItem(executed_index);
				IndigoSequenceItem *seq_item = nullptr;
				int item_count = w->m_sequence_editor2->itemCount();
				for (int i = executed_index + 1; i < item_count; i++) {
					seq_item = w->m_sequence_editor2->getItemAt(i);
					if (seq_item) {
						seq_item->setIdle();
					}
				}
			}

			w->set_text(w->m_imager_status_label, "<img src=\":resource/led-orange.png\"> In progress");
			w->m_seq_sequence_progress->setValue(complete);
			w->m_seq_sequence_progress->setFormat("Sequence: %v\% complete");
		} else if (property->state == INDIGO_OK_STATE) {
			if (steps_match) w->m_sequence_editor2->enable(true);
			w->set_text(w->m_imager_status_label, "<img src=\":resource/led-green.png\"> Complete");
			w->set_widget_state(w->m_seq_start_button, INDIGO_OK_STATE);
			w->m_seq_start_button->setIcon(QIcon(":resource/record.png"));

			if(sequence_step >= 0) { // NOTE: should be sequence_step not executed_index
				//indigo_error("SEQUENCE_STATE -> sequence step %d -> %d", sequence_step, executed_index);
				w->m_seq_sequence_progress->setValue(complete);
				w->m_seq_sequence_progress->setFormat("Sequence: %v\% complete");
				w->set_text(w->m_seq_esimated_duration, QString("Total exposure: ") + QString(indigo_dtos(exposure_total, "%02d:%02d:%02.0f")));
			} else {
				w->set_text(w->m_imager_status_label, "<img src=\":resource/led-grey.png\"> Idle");
				w->m_seq_exposure_progress->setRange(0, 1);
				w->m_seq_exposure_progress->setValue(0);
				w->m_seq_exposure_progress->setFormat("Exposure: Idle");
				w->m_seq_batch_progress->setRange(0, 1);
				w->m_seq_batch_progress->setValue(0);
				w->m_seq_batch_progress->setFormat("Process: Idle");
				w->m_seq_sequence_progress->setValue(0);
				w->m_seq_sequence_progress->setFormat("Sequence: Idle");
				w->set_text(w->m_seq_esimated_duration, QString("Total exposure: ") + QString(indigo_dtos(0, "%02d:%02d:%02.0f")));
			}
		} else if (property->state == INDIGO_ALERT_STATE) {
			if (steps_match) w->m_sequence_editor2->enable(true);
			w->set_text(w->m_seq_esimated_duration, QString("Total exposure: ") + QString(indigo_dtos(exposure_total, "%02d:%02d:%02.0f")));
			w->set_widget_state(w->m_seq_start_button, INDIGO_OK_STATE);
			w->m_seq_start_button->setIcon(QIcon(":resource/record.png"));

			w->set_text(w->m_imager_status_label, "<img src=\":resource/led-red.png\"> Failed");
			w->m_seq_sequence_progress->setValue(complete);
			w->m_seq_sequence_progress->setFormat("Sequence: Failed (%v\% cpmplete)");
		}
	} else if (!strcmp(property->name, "SEQUENCE_STEP_STATE")) {
		// If the server reports a different number of steps than the local editor holds,
		// the sequences are out of sync — leave the editor enabled and untouched.
		// Disabled items are comments in the script, so only the executed ones count.
		if (property->count != w->m_sequence_editor2->executedItemCount()) {
			w->m_sequence_editor2->enable(true);
			return;
		}
		int loop_iteration = -1;
		int loop_at_step = -1;
		indigo_property *p = properties.get(property->device, "LOOP_0");
		if (p) {
			for (int i = 0; i < p->count; i++) {
				if (client_match_item(&p->items[i], "STEP")) {
					loop_at_step = (int)p->items[i].number.value;
				}
				if (client_match_item(&p->items[i], "COUNT")) {
					loop_iteration = (int)p->items[i].number.value;
				}
			}
		}
		int loop_at_index = w->m_sequence_editor2->getItemIndexByExecutedStep(loop_at_step);

		for (int i = 0; i < property->count; i++) {
			IndigoSequenceItem *seq_item = nullptr;
			int index = w->m_sequence_editor2->getItemIndexByExecutedStep(i);
			seq_item = w->m_sequence_editor2->getItemAt(index);
			if (seq_item) {
				if (property->items[i].light.value == INDIGO_ALERT_STATE) {
					seq_item->setAlert();
				} else if (property->items[i].light.value == INDIGO_OK_STATE) {
					seq_item->setOk();
				} else if (property->items[i].light.value == INDIGO_BUSY_STATE) {
					seq_item->setBusy();
				} else if(property->items[i].light.value == INDIGO_IDLE_STATE) {
					seq_item->setIdle();
				}
				if (i == loop_at_step) {
					seq_item->setIteration(loop_iteration + 1);
				} else {
					seq_item->setIteration(0);
				}
			}
		}
	}
}

void handle_scripting_on_load_script(ImagerWindow *w, indigo_property *property) {
	bool enable_new = false;
	bool ain_sequence = false;
	int ain_sequence_index = -1;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_SCRIPTING_ADD_SCRIPT_PROPERTY_NAME)) {
			enable_new = property->items[i].sw.value;
		}
		if (!strcmp(property->items[i].label, AIN_SEQUENCE_NAME)) {
			ain_sequence = property->items[i].sw.value;
			ain_sequence_index = i;
		}
	}

	QtConcurrent::run(QThreadPool::globalInstance(), [=]() {
		if (enable_new) {
			indigo_change_switch_property_1(
				nullptr,
				property->device,
				AGENT_SCRIPTING_ON_LOAD_SCRIPT_PROPERTY_NAME,
				AGENT_SCRIPTING_ADD_SCRIPT_PROPERTY_NAME,
				false
			);
		}
		if (ain_sequence && ain_sequence_index >= 0) {
			indigo_change_switch_property_1(
				nullptr,
				property->device,
				AGENT_SCRIPTING_ON_LOAD_SCRIPT_PROPERTY_NAME,
				property->items[ain_sequence_index].name,
				false
			);
		}
	});
}

static QString corr_response_verdict_html(const BalanceBar *bar, double v, bool valid) {
	if (!valid) {
		return QStringLiteral("n/a");
	}
	const QString sign = (v >= 0.0) ? QStringLiteral("+") : QStringLiteral("\u2212");
	const QString text = QString("%1%2").arg(sign, QString::number(fabs(v), 'f', 2));
	return QString("<span style='color:%1;'>%2</span>").arg(bar->statusColor(v).name(), text);
}

static QString corr_response_description(const BalanceBar *bar, double v, bool valid) {
	if (!valid) {
		return QStringLiteral("Not enough data: needs more guiding to estimate correction response.");
	}
	const double a = fabs(v);
	if (a <= bar->okThreshold()) {
		return QStringLiteral("<b>Balanced:</b> This axis is well tuned.");
	} else if (v > 0.0) {
		return (a <= bar->warnThreshold())
			? QStringLiteral("<b>Slightly under-correcting:</b> the error lingers a bit too long in the same direction.")
			: QStringLiteral("<b>Under-correcting:</b> the error persists in the same direction frame after frame. Try a stronger/faster response on this axis.");
	} else {
		return (a <= bar->warnThreshold())
			? QStringLiteral("<b>Slightly over-correcting:</b> the error alternates sign a bit too often.")
			: QStringLiteral("<b>Over-correcting:</b> the error alternates sign frame after frame (oscillation). Try a gentler/slower response on this axis.");
	}
}

void update_guider_stats(ImagerWindow *w, indigo_property *property) {
	double ref_x = 0, ref_y = 0;
	double d_ra = 0, d_dec = 0;
	double d_ra_s = 0, d_dec_s = 0;
	double cor_ra = 0, cor_dec = 0;
	double rmse_ra = 0, rmse_dec = 0, dither_rmse = 0;
	double rmse_ra_s = 0, rmse_dec_s = 0;
	double rmse_ra_st = 0, rmse_dec_st = 0;
	double rmse_ra_s_st = 0, rmse_dec_s_st = 0;
	bool has_rmse_ra_st = false, has_rmse_dec_st = false;
	bool has_rmse_ra_s_st = false, has_rmse_dec_s_st = false;
	double d_x = 0, d_y = 0;
	int frame_count = -1;
	bool is_dithering = false;
	int guider_phase = 0;
	double corr_response_ra = 0, corr_response_dec = 0;
	bool has_corr_response_ra = false, has_corr_response_dec = false;

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_FRAME_ITEM_NAME)) {
			frame_count = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_PHASE_ITEM_NAME)) {
			guider_phase = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_REFERENCE_X_ITEM_NAME)) {
			ref_x = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_REFERENCE_Y_ITEM_NAME)) {
			ref_y = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_DRIFT_RA_ITEM_NAME)) {
			d_ra = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_DRIFT_DEC_ITEM_NAME)) {
			d_dec = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_DRIFT_RA_S_ITEM_NAME)) {
			d_ra_s = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_DRIFT_DEC_S_ITEM_NAME)) {
			d_dec_s = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_DRIFT_X_ITEM_NAME)) {
			d_x = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_DRIFT_Y_ITEM_NAME)) {
			d_y = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_RMSE_RA_ITEM_NAME)) {
			rmse_ra = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_RMSE_DEC_ITEM_NAME)) {
			rmse_dec = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_RMSE_RA_S_ITEM_NAME)) {
			rmse_ra_s = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_RMSE_DEC_S_ITEM_NAME)) {
			rmse_dec_s = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_RMSE_RA_ST_ITEM_NAME)) {
			rmse_ra_st = property->items[i].number.value;
			has_rmse_ra_st = true;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_RMSE_DEC_ST_ITEM_NAME)) {
			rmse_dec_st = property->items[i].number.value;
			has_rmse_dec_st = true;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_RMSE_RA_S_ST_ITEM_NAME)) {
			rmse_ra_s_st = property->items[i].number.value;
			has_rmse_ra_s_st = true;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_RMSE_DEC_S_ST_ITEM_NAME)) {
			rmse_dec_s_st = property->items[i].number.value;
			has_rmse_dec_s_st = true;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_CORR_RA_ITEM_NAME)) {
			cor_ra = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_CORR_DEC_ITEM_NAME)) {
			cor_dec = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_DITHERING_ITEM_NAME)) {
			dither_rmse = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_CORR_RESPONSE_RA_ITEM_NAME)) {
			corr_response_ra = property->items[i].number.value;
			has_corr_response_ra = true;
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_STATS_CORR_RESPONSE_DEC_ITEM_NAME)) {
			corr_response_dec = property->items[i].number.value;
			has_corr_response_dec = true;
		}
	}

	if(conf.guider_display == SHOW_RA_DEC_S_DRIFT) {
		int focal_length = (int)w->m_guider_focal_lenght->value();
		if (focal_length <= 0 && w->m_guider_data_1 == &w->m_drift_data_ra_s) {
			indigo_log("Guider focal length not set will use pixels");
			w->select_guider_data(SHOW_RA_DEC_DRIFT);
			w->redraw_guider_data();
		} else if (focal_length > 0 && w->m_guider_data_1 != &w->m_drift_data_ra_s) {
			indigo_log("Focal length set will use arcseconds");
			w->select_guider_data(SHOW_RA_DEC_S_DRIFT);
			w->redraw_guider_data();
		}
	}

	indigo_property *p = properties.get(property->device, AGENT_START_PROCESS_PROPERTY_NAME);
	if (p) {
		for (int i = 0; i < p->count; i++) {
			if (client_match_item(&p->items[i], AGENT_GUIDER_START_GUIDING_ITEM_NAME) && p->items[i].sw.value) {
				w->m_guider_process = 1;
				if (dither_rmse == 0) {
					w->set_guider_label(INDIGO_OK_STATE, " Guiding... ");
				} else {
					is_dithering = true;
					w->set_guider_label(INDIGO_BUSY_STATE, " Dithering... ");
				}

				if (frame_count == 0 || frame_count < w->m_guider_frame_count) {
					// New guiding session: frame_count == 0 marks a fresh start;
					// a frame_count that went backwards means we missed the frame 0
					// update (e.g. after a reconnect, or the switch was cached after
					// the stats update) - reset so we do not append to stale data
					// from the previous session.
					w->reset_guider_data();
				}
				if (frame_count > 0 && frame_count > w->m_guider_frame_count) {
					w->m_drift_data_ra.append(d_ra);
					w->m_drift_data_dec.append(d_dec);
					w->m_drift_data_ra_s.append(d_ra_s);
					w->m_drift_data_dec_s.append(d_dec_s);
					w->m_pulse_data_ra.append(cor_ra);
					w->m_pulse_data_dec.append(cor_dec);
					w->m_drift_data_x.append(d_x);
					w->m_drift_data_y.append(d_y);
					w->m_dither_data.append(is_dithering ? 1.0 : 0.0);

					if (w->m_drift_data_dec.size() > GUIDER_MAX_DATA_POINTS) {
						w->m_drift_data_dec.removeFirst();
						w->m_drift_data_ra.removeFirst();
						w->m_drift_data_dec_s.removeFirst();
						w->m_drift_data_ra_s.removeFirst();
						w->m_pulse_data_ra.removeFirst();
						w->m_pulse_data_dec.removeFirst();
						w->m_drift_data_x.removeFirst();
						w->m_drift_data_y.removeFirst();
						w->m_dither_data.removeFirst();
					}
					w->redraw_guider_data();
				}
				w->m_guider_frame_count = frame_count;
				break;
			}
		}
		if (p->state == INDIGO_BUSY_STATE) {
			w->move_guider_reference(ref_x, ref_y);
			if (w->m_guider_process && w->m_guide_log && conf.guider_save_log && frame_count > 1 && guider_phase != INDIGO_GUIDER_PHASE_DONE) {
				char time_str[255];
				get_timestamp(time_str);
				fprintf(
					w->m_guide_log,
					"\"%s\", %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, %.3f, %d\n",
					time_str,
					d_x, d_y,
					d_ra, d_dec,
					d_ra_s, d_dec_s,
					rmse_ra, rmse_dec,
					rmse_ra_s, rmse_dec_s,
					cor_ra, cor_dec,
					is_dithering
				);
				fflush(w->m_guide_log);
			}
		} else {
			w->move_guider_reference(0, 0);
		}
	}

	char label_str[50];
	// Arcsec while the arcsec drift graph is shown, pixels otherwise.
	bool arcsec = (conf.guider_display == SHOW_RA_DEC_S_DRIFT && w->m_guider_data_1 == &w->m_drift_data_ra_s);
	// RMSE source: use short-term (_ST items) only if selected AND actually
	// reported by the guider agent; otherwise fall back to whole-session RMSE.
	bool st_available = arcsec ? (has_rmse_ra_s_st && has_rmse_dec_s_st)
	                           : (has_rmse_ra_st && has_rmse_dec_st);
	bool use_short_term = (conf.guider_rmse_display == SHOW_RMSE_SHORT_TERM) && st_available;
	double rmse_ra_disp, rmse_dec_disp;
	if (use_short_term) {
		rmse_ra_disp = arcsec ? rmse_ra_s_st : rmse_ra_st;
		rmse_dec_disp = arcsec ? rmse_dec_s_st : rmse_dec_st;
	} else {
		rmse_ra_disp = arcsec ? rmse_ra_s : rmse_ra;
		rmse_dec_disp = arcsec ? rmse_dec_s : rmse_dec;
	}
	if (arcsec) {
		snprintf(label_str, 50, "%+.2f\"  %+.2f\"", d_ra_s, d_dec_s);
		w->set_text(w->m_guider_rd_drift_label, label_str);
		snprintf(label_str, 50, "%.2f\"  %.2f\"", rmse_ra_disp, rmse_dec_disp);
		w->set_text(w->m_guider_rmse_label, label_str);
	} else {
		snprintf(label_str, 50, "%+.2f  %+.2f px", d_ra, d_dec);
		w->set_text(w->m_guider_rd_drift_label, label_str);
		snprintf(label_str, 50, "%.2f  %.2f px", rmse_ra_disp, rmse_dec_disp);
		w->set_text(w->m_guider_rmse_label, label_str);
	}

	w->set_text(w->m_guider_rmse_mode_label, use_short_term ? "(short-term)" : "(session)");
	QString rmse_tooltip;
	if (use_short_term) {
		rmse_tooltip = "Short-term RMSE over the most recent frames.";
	} else if (conf.guider_rmse_display == SHOW_RMSE_SHORT_TERM) {
		rmse_tooltip = "Short-term RMSE is not reported by the guider agent; showing whole-session RMSE.";
	} else {
		rmse_tooltip = "RMSE over the whole guide session.";
	}
	w->set_tooltip(w->m_guider_rmse_label, rmse_tooltip);
	w->set_tooltip(w->m_guider_rmse_mode_label, rmse_tooltip);

	snprintf(label_str, 50, "%+.2f  %+.2f px", d_x, d_y);
	w->set_text(w->m_guider_xy_drift_label, label_str);

	snprintf(label_str, 50, "%+.2f  %+.2f s", cor_ra, cor_dec);
	w->set_text(w->m_guider_pulse_label, label_str);

	/* Both models report their own state, show the one in use. */
	update_gp_model_state(w, property, w->m_ra_correction_mode == ImagerWindow::GUIDER_CORRECTION_MKGP);

	bool corr_response_supported = has_corr_response_ra && has_corr_response_dec;
	bool corr_response_ready = corr_response_supported && frame_count >= 100;
	w->m_guider_corr_response_ra_bar->setValue(corr_response_ra, corr_response_ready);
	w->m_guider_corr_response_dec_bar->setValue(corr_response_dec, corr_response_ready);
	if (corr_response_supported) {
		w->configure_corr_response(
			w->m_guider_corr_response_ra_label, w->m_guider_corr_response_ra_bar, true,
			corr_response_verdict_html(w->m_guider_corr_response_ra_bar, corr_response_ra, corr_response_ready),
			corr_response_description(w->m_guider_corr_response_ra_bar, corr_response_ra, corr_response_ready));
		w->configure_corr_response(
			w->m_guider_corr_response_dec_label, w->m_guider_corr_response_dec_bar, true,
			corr_response_verdict_html(w->m_guider_corr_response_dec_bar, corr_response_dec, corr_response_ready),
			corr_response_description(w->m_guider_corr_response_dec_bar, corr_response_dec, corr_response_ready));
	} else {
		w->configure_corr_response(
			w->m_guider_corr_response_ra_label, w->m_guider_corr_response_ra_bar, false,
			"<span style='color:#999;'>Not reported</span>",
			"The guider agent does not report the correction response metric.");
		w->configure_corr_response(
			w->m_guider_corr_response_dec_label, w->m_guider_corr_response_dec_bar, false,
			"<span style='color:#999;'>Not reported</span>",
			"The guider agent does not report the correction response metric.");
	}
}

void update_guider_settings(ImagerWindow *w, indigo_property *property) {
	indigo_debug("Set %s", property->name);
	for (int i = 0; i < property->count; i++) {
		indigo_debug("Set %s = %f", property->items[i].name, property->items[i].number.value);
		if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_EXPOSURE_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guider_exposure);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_DELAY_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guider_delay);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_CAL_STEPS_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_cal_steps);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_CAL_DRIFT_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_cal_drift);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_STEP_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_cal_step);
			w->set_special_value_text(w->m_guide_cal_step, property->items[i].number.min == 0 ? "Auto" : "");
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_BACKLASH_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_dec_backlash);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_ANGLE_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_rotation);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_SPEED_RA_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_ra_speed);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_SPEED_DEC_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_dec_speed);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_MIN_ERR_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_min_error);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_MIN_PULSE_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_min_pulse);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_MAX_PULSE_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_max_pulse);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_AGG_RA_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_pi_guide_ra_aggr);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_AGG_DEC_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_pi_guide_dec_aggr);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_I_GAIN_RA_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_pi_guide_i_gain_ra);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_I_GAIN_DEC_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_pi_guide_i_gain_dec);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_STACK_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_guide_is);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_HYSTERESIS_AGG_RA_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_hyst_guide_ra_aggr);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_HYSTERESIS_AGG_DEC_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_hyst_guide_dec_aggr);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_HYSTERESIS_HIST_RA_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_hyst_guide_hysteresis_ra);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_HYSTERESIS_HIST_DEC_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_hyst_guide_hysteresis_dec);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_LINEAR_TREND_AGG_RA_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_lt_guide_ra_aggr);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_LINEAR_TREND_AGG_DEC_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_lt_guide_dec_aggr);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_RESIST_SWITCH_AGG_DEC_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_rswitch_guide_dec_aggr);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_RESIST_SWITCH_FAST_THRSH_DEC_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_rswitch_fast_threshild);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_PPEC_REACTIVE_GAIN_RA_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_ppec_guide_reactive_gain_ra);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_PPEC_PRED_GAIN_RA_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_ppec_guide_pred_gain_ra);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_PPEC_PERIOD_RA_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_ppec_guide_period_ra);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_MKGP_REACTIVE_GAIN_RA_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_mkgp_guide_reactive_gain_ra);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_MKGP_PRED_GAIN_RA_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_mkgp_guide_pred_gain_ra);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_MKGP_PERIOD_RA_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_mkgp_guide_period_ra);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_MKGP_PERIOD2_RA_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_mkgp_guide_period2_ra);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_DITHERING_AMOUNT_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_dither_aggr);
		} else if (client_match_item(&property->items[i], AGENT_GUIDER_SETTINGS_DITHERING_TIME_LIMIT_ITEM_NAME)) {
			configure_spinbox(w, &property->items[i], property->perm, w->m_dither_to);
		}
	}
}

void update_guider_reverse_dec(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);

	w->set_enabled(w->m_guider_reverse_dec_cbox, true);
	w->set_checkbox_state(w->m_guider_reverse_dec_cbox, Qt::Unchecked);

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_GUIDER_FLIP_REVERSES_DEC_ENABLED_ITEM_NAME)) {
			if (property->items[i].sw.value) w->set_checkbox_state(w->m_guider_reverse_dec_cbox, Qt::Checked);
			break;
		}
	}
}

void update_guider_apply_dec_backlash(ImagerWindow *w, indigo_property *property) {
	indigo_debug("change %s", property->name);

	w->set_enabled(w->m_guider_apply_backlash_cbox, true);
	w->set_checkbox_state(w->m_guider_apply_backlash_cbox, Qt::Unchecked);

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_GUIDER_APPLY_DEC_BACKLASH_ENABLED_ITEM_NAME)) {
			if (property->items[i].sw.value) w->set_checkbox_state(w->m_guider_apply_backlash_cbox, Qt::Checked);
			break;
		}
	}
}

void log_guide_header(ImagerWindow *w, char *device_name) {
	char time_str[255];
	if (w->m_guide_log == nullptr || device_name == nullptr) return;

	get_timestamp(time_str);
	fprintf(w->m_guide_log, "\nGuiding started at %s\n", time_str);

	char camera_name[INDIGO_VALUE_SIZE] = {0};
	char guider_name[INDIGO_VALUE_SIZE] = {0};
	indigo_property *dev_p = properties.get(device_name, FILTER_CCD_LIST_PROPERTY_NAME);
	if (dev_p) {
		for (int i = 0; i < dev_p->count; i++) {
			if (dev_p->items[i].sw.value && strcmp(dev_p->items[i].name, "NONE")) {
				strncpy(camera_name, dev_p->items[i].label, INDIGO_VALUE_SIZE - 1);
				break;
			}
		}
	}
	dev_p = properties.get(device_name, FILTER_GUIDER_LIST_PROPERTY_NAME);
	if (dev_p) {
		for (int i = 0; i < dev_p->count; i++) {
			if (dev_p->items[i].sw.value && strcmp(dev_p->items[i].name, "NONE")) {
				strncpy(guider_name, dev_p->items[i].label, INDIGO_VALUE_SIZE - 1);
				break;
			}
		}
	}
	fprintf(w->m_guide_log, "Camera: '%s', Guider: '%s'\n", camera_name, guider_name);

	double mount_ra = 0;
	double mount_dec = 0;
	bool mount_coordinates_valid = false;
	indigo_property *mount_p = properties.get(device_name, AGENT_GUIDER_MOUNT_COORDINATES_PROPERTY_NAME);
	if (mount_p) {
		for (int i = 0; i < mount_p->count; i++) {
			if (client_match_item(&mount_p->items[i], AGENT_GUIDER_MOUNT_COORDINATES_RA_ITEM_NAME)) {
				mount_ra = mount_p->items[i].number.value;
				mount_coordinates_valid = true;
			} else if (client_match_item(&mount_p->items[i], AGENT_GUIDER_MOUNT_COORDINATES_DEC_ITEM_NAME)) {
				mount_dec = mount_p->items[i].number.value;
				mount_coordinates_valid = true;
			}
		}
	}
	if (mount_coordinates_valid) {
		fprintf(
			w->m_guide_log,
			"Mount Coordinates: RA = %s, Dec = %s\n",
			indigo_dtos(mount_ra, "%d:%02d:%04.1f"),
			indigo_dtos(mount_dec, "%d:%02d:%04.1f")
		);
	}

	indigo_property *p = properties.get(device_name, AGENT_GUIDER_DETECTION_MODE_PROPERTY_NAME);
	if (p) {
		char method[INDIGO_VALUE_SIZE] = {0};
		for (int i = 0; i < p->count; i++ ) {
			if (p->items[i].sw.value) {
				strncpy(method, p->items[i].label, INDIGO_VALUE_SIZE);
				break;
			}
		}
		p = properties.get(device_name, AGENT_GUIDER_SELECTION_PROPERTY_NAME);
		if (p) {
			int radius = 0;
			int star_count = 0;
			int edge_clipping = 0;
			for (int i = 0; i < p->count; i++) {
				if (client_match_item(&p->items[i], AGENT_GUIDER_SELECTION_RADIUS_ITEM_NAME)) {
					radius = (int)round(p->items[i].number.value);
				} else if (client_match_item(&p->items[i], AGENT_GUIDER_SELECTION_STAR_COUNT_ITEM_NAME)) {
					star_count = (int)p->items[i].number.value;
				} else if (client_match_item(&p->items[i], AGENT_GUIDER_SELECTION_EDGE_CLIPPING_ITEM_NAME)) {
					edge_clipping = (int)p->items[i].number.value;
				}
			}
			fprintf(w->m_guide_log, "Method: '%s', Parameters: Radius = %d px, Star count = %d, Edge clipping = %d px\n", method, radius, star_count, edge_clipping);
		}

		p = properties.get(device_name, AGENT_GUIDER_SETTINGS_PROPERTY_NAME);
		double exposure = 0;
		double delay = 0;
		double min_err = 0;
		double min_pulse = 0;
		double max_pulse = 0;
		double ra_aggr = 0;
		double dec_aggr = 0;
		double i_gain_ra = 0;
		double i_gain_dec = 0;
		double stack = 0;
		double hyst_aggr_ra = 0;
		double hyst_aggr_dec = 0;
		double hyst_hist_ra = 0;
		double hyst_hist_dec = 0;
		double lt_aggr_ra = 0;
		double lt_aggr_dec = 0;
		double rs_aggr_dec = 0;
		double rs_fast_thresh_dec = 0;
		double ppec_reactive_gain_ra = 0;
		double ppec_pred_gain_ra = 0;
		double ppec_period_ra = 0;
		double mkgp_reactive_gain_ra = 0;
		double mkgp_pred_gain_ra = 0;
		double mkgp_period_ra = 0;
		double mkgp_period2_ra = 0;
		double cal_speed_ra = 0;
		double cal_speed_dec = 0;
		double cal_angle = 0;
		for (int i = 0; i < p->count; i++) {
			if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_SPEED_RA_ITEM_NAME)) {
				cal_speed_ra = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_SPEED_DEC_ITEM_NAME)) {
				cal_speed_dec = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_ANGLE_ITEM_NAME)) {
				cal_angle = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_EXPOSURE_ITEM_NAME)) {
				exposure = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_DELAY_ITEM_NAME)) {
				delay = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_MIN_ERR_ITEM_NAME)) {
				min_err = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_MIN_PULSE_ITEM_NAME)) {
				min_pulse = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_MAX_PULSE_ITEM_NAME)) {
				max_pulse = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_AGG_RA_ITEM_NAME)) {
				ra_aggr = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_AGG_DEC_ITEM_NAME)) {
				dec_aggr = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_I_GAIN_RA_ITEM_NAME)) {
				i_gain_ra = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_I_GAIN_DEC_ITEM_NAME)) {
				i_gain_dec = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_STACK_ITEM_NAME)) {
				stack = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_HYSTERESIS_AGG_RA_ITEM_NAME)) {
				hyst_aggr_ra = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_HYSTERESIS_AGG_DEC_ITEM_NAME)) {
				hyst_aggr_dec = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_HYSTERESIS_HIST_RA_ITEM_NAME)) {
				hyst_hist_ra = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_HYSTERESIS_HIST_DEC_ITEM_NAME)) {
				hyst_hist_dec = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_LINEAR_TREND_AGG_RA_ITEM_NAME)) {
				lt_aggr_ra = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_LINEAR_TREND_AGG_DEC_ITEM_NAME)) {
				lt_aggr_dec = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_RESIST_SWITCH_AGG_DEC_ITEM_NAME)) {
				rs_aggr_dec = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_RESIST_SWITCH_FAST_THRSH_DEC_ITEM_NAME)) {
				rs_fast_thresh_dec = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_PPEC_REACTIVE_GAIN_RA_ITEM_NAME)) {
				ppec_reactive_gain_ra = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_PPEC_PRED_GAIN_RA_ITEM_NAME)) {
				ppec_pred_gain_ra = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_PPEC_PERIOD_RA_ITEM_NAME)) {
				ppec_period_ra = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_MKGP_REACTIVE_GAIN_RA_ITEM_NAME)) {
				mkgp_reactive_gain_ra = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_MKGP_PRED_GAIN_RA_ITEM_NAME)) {
				mkgp_pred_gain_ra = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_MKGP_PERIOD_RA_ITEM_NAME)) {
				mkgp_period_ra = p->items[i].number.value;
			} else if (client_match_item(&p->items[i], AGENT_GUIDER_SETTINGS_MKGP_PERIOD2_RA_ITEM_NAME)) {
				mkgp_period2_ra = p->items[i].number.value;
			}
		}
		fprintf(
			w->m_guide_log,
			"Guider Settings: Exp = %.3f s, Delay = %.3f s, Min Error = %.3f px, Min Pulse = %.3f s, Max Pulse = %.3f s\n",
			exposure,
			delay,
			min_err,
			min_pulse,
			max_pulse
		);

		fprintf(
			w->m_guide_log,
			"Calibration: RA = %.4f px/s, Dec = %.4f px/s, Angle = %.3f deg\n",
			cal_speed_ra,
			cal_speed_dec,
			cal_angle
		);

		switch (w->m_ra_correction_mode) {
			case ImagerWindow::GUIDER_CORRECTION_PI:
				fprintf(w->m_guide_log, "RA Settings [PI]: Aggr = %.3f %%, I Gain = %.3f, PI Stack = %.0f\n", ra_aggr, i_gain_ra, stack);
				break;
			case ImagerWindow::GUIDER_CORRECTION_HYSTERESIS:
				fprintf(w->m_guide_log, "RA Settings [Hysteresis]: Aggr = %.3f %%, Hysteresis = %.3f %%\n", hyst_aggr_ra, hyst_hist_ra);
				break;
			case ImagerWindow::GUIDER_CORRECTION_LINEAR_TREND:
				fprintf(w->m_guide_log, "RA Settings [Linear Trend]: Aggr = %.3f %%\n", lt_aggr_ra);
				break;
			case ImagerWindow::GUIDER_CORRECTION_PPEC:
				fprintf(w->m_guide_log, "RA Settings [PPEC]: Reactive Gain = %.3f %%, Predictive Gain = %.3f %%, Worm Period = %.3f s\n", ppec_reactive_gain_ra, ppec_pred_gain_ra, ppec_period_ra);
				break;
			case ImagerWindow::GUIDER_CORRECTION_MKGP:
				fprintf(w->m_guide_log, "RA Settings [Multi Kernel GP]: Reactive Gain = %.3f %%, Predictive Gain = %.3f %%, Worm Period = %.3f s, 2nd Stage Period = %.3f s\n", mkgp_reactive_gain_ra, mkgp_pred_gain_ra, mkgp_period_ra, mkgp_period2_ra);
				break;
			default:
				fprintf(w->m_guide_log, "RA Settings [Unknown]: Correction algorithm not available\n");
				break;
		}

		switch (w->m_dec_correction_mode) {
			case ImagerWindow::GUIDER_CORRECTION_PI:
				fprintf(w->m_guide_log, "Dec Settings [PI]: Aggr = %.3f %%, I Gain = %.3f, PI Stack = %.0f\n", dec_aggr, i_gain_dec, stack);
				break;
			case ImagerWindow::GUIDER_CORRECTION_HYSTERESIS:
				fprintf(w->m_guide_log, "Dec Settings [Hysteresis]: Aggr = %.3f %%, Hysteresis = %.3f %%\n", hyst_aggr_dec, hyst_hist_dec);
				break;
			case ImagerWindow::GUIDER_CORRECTION_LINEAR_TREND:
				fprintf(w->m_guide_log, "Dec Settings [Linear Trend]: Aggr = %.3f %%\n", lt_aggr_dec);
				break;
			case ImagerWindow::GUIDER_CORRECTION_RESIST_SWITCH:
				fprintf(w->m_guide_log, "Dec Settings [Resist Switch]: Aggr = %.3f %%, Fast-switch Threshold = %.3f px\n", rs_aggr_dec, rs_fast_thresh_dec);
				break;
			default:
				fprintf(w->m_guide_log, "Dec Settings [Unknown]: Correction algorithm not available\n");
				break;
		}
	}
	fprintf(w->m_guide_log, "Timestamp, X Dif, Y Dif, RA Dif, Dec Dif, RA Dif(\"), Dec Dif(\"), RMSE RA, RMSE Dec, RMSE RA(\"), RMSE Dec(\"), Ra Correction, Dec Correction, Dithering\n");
	fflush(w->m_guide_log);
}

void agent_guider_start_process_change(ImagerWindow *w, indigo_property *property) {
	char time_str[255];

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_GUIDER_CLEAR_SELECTION_ITEM_NAME)) {
			w->m_has_clear_guider_selection = true;
		}
	}

	if (property->state==INDIGO_BUSY_STATE) {
		for (int i = 0; i < property->count; i++) {
			indigo_debug("Set %s = %f", property->items[i].name, property->items[i].number.value);
			if (client_match_item(&property->items[i], AGENT_GUIDER_START_CALIBRATION_ITEM_NAME) && property->items[i].sw.value) {
				w->set_widget_state(w->m_guider_calibrate_button, property->state);
				w->set_widget_state(w->m_guider_guide_button, INDIGO_OK_STATE);
				w->set_widget_state(w->m_guider_preview_button, INDIGO_OK_STATE);
				w->set_guider_label(INDIGO_BUSY_STATE, " Calibrating... ");
				w->set_enabled(w->m_guider_calibrate_button, true);
				w->set_enabled(w->m_guider_guide_button, false);
				w->set_enabled(w->m_guider_preview_button, false);
			} else if (client_match_item(&property->items[i], AGENT_GUIDER_START_GUIDING_ITEM_NAME) && property->items[i].sw.value) {
				w->set_widget_state(w->m_guider_calibrate_button, INDIGO_OK_STATE);
				w->set_widget_state(w->m_guider_guide_button, property->state);
				w->set_widget_state(w->m_guider_preview_button, INDIGO_OK_STATE);
				w->set_guider_label(INDIGO_OK_STATE, " Guiding... ");
				w->set_enabled(w->m_guider_calibrate_button, false);
				w->set_enabled(w->m_guider_guide_button, true);
				w->set_enabled(w->m_guider_preview_button, false);
				if (w->m_guide_log && conf.guider_save_log && w->m_guider_process == 0) {
					w->m_guider_process = 1;
					log_guide_header(w, property->device);
				}
			} else if (client_match_item(&property->items[i], AGENT_GUIDER_START_PREVIEW_ITEM_NAME) && property->items[i].sw.value) {
				w->set_widget_state(w->m_guider_calibrate_button, INDIGO_OK_STATE);
				w->set_widget_state(w->m_guider_guide_button, INDIGO_OK_STATE);
				w->set_widget_state(w->m_guider_preview_button, property->state);
				w->set_guider_label(INDIGO_BUSY_STATE, " Preview... ");
				w->set_enabled(w->m_guider_calibrate_button, false);
				w->set_enabled(w->m_guider_guide_button, false);
				w->set_enabled(w->m_guider_preview_button, true);
			}
		}
	} else {
		w->set_widget_state(w->m_guider_preview_button, property->state);
		w->set_widget_state(w->m_guider_calibrate_button, property->state);
		w->set_widget_state(w->m_guider_guide_button, property->state);
		if (property->state == INDIGO_ALERT_STATE) {
			w->set_guider_label(INDIGO_ALERT_STATE, " Process failed ");
			if (w->m_guide_log && conf.guider_save_log && w->m_guider_process) {
				w->m_guider_process = 0;
				get_timestamp(time_str);
				fprintf(w->m_guide_log, "Process failed at %s\n", time_str);
				fflush(w->m_guide_log);
			}
		} else {
			w->set_guider_label(INDIGO_IDLE_STATE, " Stopped ");
			if (w->m_guide_log && conf.guider_save_log && w->m_guider_process == 1) {
				w->m_guider_process = 0;
				get_timestamp(time_str);
				fprintf(w->m_guide_log, "Guiding finished at %s\n", time_str);
				fflush(w->m_guide_log);
			}
		}
		w->set_enabled(w->m_guider_preview_button, true);
		w->set_enabled(w->m_guider_calibrate_button, true);
		w->set_enabled(w->m_guider_guide_button, true);
		w->move_guider_reference(0, 0);
	}
}

void change_server_disk_usage(ImagerWindow *w, indigo_property *property) {
	if (!w || !property) return;
	double free_space = 0;
	double total_space = 0;

	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_IMAGER_DISK_USAGE_FREE_ITEM_NAME)) {
			free_space = property->items[i].number.value;
		} else if (client_match_item(&property->items[i], AGENT_IMAGER_DISK_USAGE_TOTAL_ITEM_NAME)) {
			total_space = property->items[i].number.value;
		}
	}
	w->update_server_disk_usage(total_space, free_space, property->state);
}


void ImagerWindow::on_window_log(indigo_property* property, const char *message) {
	char log_line[512];
	int state = INDIGO_OK_STATE;

	if (!message) return;

	if (property) {
		if (property->name[0] != '\0') {
			snprintf(log_line, 512, "%s.%s: %s", property->device, property->name, message);
		} else {
			snprintf(log_line, 512, "%s: %s", property->device, message);
		}
		state = property->state;
	} else {
		snprintf(log_line, 512, "%s", message);
	}
	window_log(log_line, state);
}

void configure_guider_overlays(ImagerWindow *w, char *device, indigo_property *property) {
	if (device == nullptr) return;

	indigo_property *p = nullptr;
	if (property) {
		p = property;
	} else {
		p = properties.get(device, AGENT_GUIDER_DETECTION_MODE_PROPERTY_NAME);
	}

	if (p) {
		if (
			indigo_get_switch(p, AGENT_GUIDER_DETECTION_SELECTION_ITEM_NAME) ||
			indigo_get_switch(p, AGENT_GUIDER_DETECTION_WEIGHTED_SELECTION_ITEM_NAME)
		) {
			w->show_guider_selection(true);
			w->show_guider_extra_selection(true);
			w->show_guider_reference(true);
			w->show_guider_edge_clipping(false);
		} else if (indigo_get_switch(p, AGENT_GUIDER_DETECTION_DONUTS_ITEM_NAME)){
			w->show_guider_selection(false);
			w->show_guider_extra_selection(false);
			w->show_guider_reference(false);
			w->show_guider_edge_clipping(true);
		} else {
			w->show_guider_selection(false);
			w->show_guider_extra_selection(false);
			w->show_guider_reference(false);
			w->show_guider_edge_clipping(false);
		}
	}
}

static void populateConfigItem(indigo_property *property, ConfigItem &configItem) {
	configItem.configAgent = QString(property->device);
	configItem.configName = QString(DEFAULT_CONFIG);
	configItem.unloadDrivers = false;
	configItem.saveDeviceConfigs = false;
	for (int i = 0; i < property->count; i++) {
		if (client_match_item(&property->items[i], AGENT_CONFIG_SETUP_AUTOSAVE_ITEM_NAME)) {
			configItem.saveDeviceConfigs = property->items[i].sw.value;
		}
		if (client_match_item(&property->items[i], AGENT_CONFIG_SETUP_UNLOAD_DRIVERS_ITEM_NAME)) {
			configItem.unloadDrivers = property->items[i].sw.value;
		}
	}
}

void ImagerWindow::property_define(indigo_property* property, char *message) {
	Q_UNUSED(message);
	char selected_agent[INDIGO_VALUE_SIZE];
	char selected_guider_agent[INDIGO_VALUE_SIZE];
	char selected_mount_agent[INDIGO_VALUE_SIZE];
	char selected_solver_agent[INDIGO_VALUE_SIZE];
	char selected_config_agent[INDIGO_VALUE_SIZE];
	char selected_scripting_agent[INDIGO_VALUE_SIZE];
	static pthread_mutex_t l_mutex = PTHREAD_MUTEX_INITIALIZER;

	selected_agent[0] = '\0';
	selected_guider_agent[0] = '\0';
	selected_mount_agent[0] = '\0';
	selected_solver_agent[0] = '\0';
	selected_config_agent[0] = '\0';
	selected_scripting_agent[0] = '\0';

	indigo_debug("[PROPERTY DEFINE] %s(): %s.%s\n", __FUNCTION__, property->device, property->name);

	if (!strncmp(property->device, "Server", 6)) {
		if (client_match_device_property(property, property->device, "LOAD")) {
			if (properties.get(property->device, property->name)) return;

			// load indigo_agent_image and indigo_agent_guider
			bool imager_not_loaded = true;
			bool guider_not_loaded = true;
			bool mount_not_loaded = true;
			bool config_not_loaded = true;
			bool scripting_not_loaded = true;
			bool scheduler_not_loaded = conf.scheduler_enabled;	// only with Load Scheduler Agent on in Settings

			indigo_property *p = properties.get(property->device, "DRIVERS");
			if (p) {
				// as the other agents, by name: a server started with drivers on its command line does not list it
				scheduler_not_loaded = conf.scheduler_enabled && !indigo_get_switch(p, "indigo_agent_scheduler");
				imager_not_loaded = !indigo_get_switch(p, "indigo_agent_imager");
				guider_not_loaded = !indigo_get_switch(p, "indigo_agent_guider");
				mount_not_loaded = !indigo_get_switch(p, "indigo_agent_mount");
				config_not_loaded = !indigo_get_switch(p, "indigo_agent_config");
				scripting_not_loaded = !indigo_get_switch(p, "indigo_agent_scripting");
			}
			m_solver_servers.insert(QString(property->device));
			request_solver_driver(QString(property->device));

			char *device_name = (char*)malloc(INDIGO_NAME_SIZE);
			strncpy(device_name, property->device, INDIGO_NAME_SIZE);
			QtConcurrent::run(QThreadPool::globalInstance(), [=]() {
				pthread_mutex_lock(&l_mutex);
				if (imager_not_loaded) {
					static const char *items[] = { "DRIVER" };
					static const char *values[] = { "indigo_agent_imager" };
					indigo_change_text_property(NULL, device_name, "LOAD", 1, items, values);
				}
				if (guider_not_loaded) {
					static const char *items[] = { "DRIVER" };
					static const char *values[] = { "indigo_agent_guider" };
					indigo_change_text_property(NULL, device_name, "LOAD", 1, items, values);
				}
				if (mount_not_loaded) {
					static const char *items[] = { "DRIVER" };
					static const char *values[] = { "indigo_agent_mount" };
					indigo_change_text_property(NULL, device_name, "LOAD", 1, items, values);
				}
				if (config_not_loaded) {
					static const char *items[] = { "DRIVER" };
					static const char *values[] = { "indigo_agent_config" };
					indigo_change_text_property(NULL, device_name, "LOAD", 1, items, values);
				}
				if (scripting_not_loaded) {
					static const char *items[] = { "DRIVER" };
					static const char *values[] = { "indigo_agent_scripting" };
					indigo_change_text_property(NULL, device_name, "LOAD", 1, items, values);
				}
				if (scheduler_not_loaded) {
					static const char *items[] = { "DRIVER" };
					static const char *values[] = { "indigo_agent_scheduler" };
					indigo_change_text_property(NULL, device_name, "LOAD", 1, items, values);
				}
				pthread_mutex_unlock(&l_mutex);
				free(device_name);
			});
		}
		if (client_match_device_property(property, property->device, SERVER_INFO_PROPERTY_NAME)) {
			on_tab_changed(m_tools_tabbar->currentIndex());
			indigo_item *item = indigo_get_item(property, SERVER_INFO_VERSION_ITEM_NAME);
			if (item) {
				int version_major = 0;
				int version_minor = 0;
				int build = 0;
				char message[INDIGO_VALUE_SIZE];
				/* a version we can not parse is treated as too old so that the warning is shown */
				if (sscanf(item->text.value, "%d.%d-%d", &version_major, &version_minor, &build) != 3) {
					version_major = version_minor = build = 0;
				}
				if ((version_major < 2 || (version_major == 3 && version_minor == 0 && build < 5)) && !properties.get(property->device, SERVER_INFO_PROPERTY_NAME)) { /* show warning only once per connection */
					snprintf(message, sizeof(message), "WARNING: Some features will not work on '%s' running Indigo %s as Ain requires 3.0-5 or newer!", property->device, item->text.value);
					window_log(message, INDIGO_BUSY_STATE);
				}
			}
		}
		return;
	}
	if(!strncmp(property->device, "Imager Agent", 12)) {
		QString name = QString(property->device);
		add_combobox_item(m_agent_imager_select, name, name);
	}
	if(!strncmp(property->device, "Guider Agent", 12)) {
		QString name = QString(property->device);
		add_combobox_item(m_agent_guider_select, name, name);
	}
	if(!strncmp(property->device, "Mount Agent", 11)) {
		QString name = QString(property->device);
		add_combobox_item(m_agent_mount_select, name, name);
	}
	if(is_solver_agent(property->device)) {
		QString name = QString(property->device);
		add_combobox_item(m_agent_solver_select, name, name);
	}
	if(!strncmp(property->device, "Scripting Agent", 15)) {
		QString name = QString(property->device);
		add_combobox_item(m_agent_scripting_select, name, name);
	}
	if ((!strncmp(property->device, "Configuration agent", 19) || !strncmp(property->device, "Configuration Agent", 19)) &&
	   (!strcmp(property->name, AGENT_CONFIG_SETUP_PROPERTY_NAME))) {
		ConfigItem configItem;
		populateConfigItem(property, configItem);
		m_config_dialog->addAgent(configItem);
	}
	if (
		(!get_selected_imager_agent(selected_agent) || strncmp(property->device, "Imager Agent", 12)) &&
		(!get_selected_guider_agent(selected_guider_agent) || strncmp(property->device, "Guider Agent", 12)) &&
		(!get_selected_mount_agent(selected_mount_agent) || strncmp(property->device, "Mount Agent", 11)) &&
		(!get_selected_solver_agent(selected_solver_agent) || !is_solver_agent(property->device)) &&
		(!get_selected_scripting_agent(selected_scripting_agent) || strncmp(property->device, "Scripting Agent", 15)) &&
		!get_selected_config_agent(selected_config_agent) &&
		strncmp(property->device, "Configuration agent", 19) &&
		strncmp(property->device, "Configuration Agent", 19)
	) {
		return;
	}

	// Config Agent
	if (client_match_device_property(property, selected_config_agent, AGENT_CONFIG_LOAD_PROPERTY_NAME)) {
		m_config_dialog->clearConfigs();
		QStringList configs;
		for (int i = 0; i < property->count; i++) {
			m_config_dialog->addConfig(property->items[i].name);
			configs.append(property->items[i].name);
		}
		SequenceItemModel::instance().setComboOptions(SC_LOAD_CONFIG, 0, configs);
	}
	if (client_match_device_property(property, selected_config_agent, AGENT_CONFIG_LAST_CONFIG_PROPERTY_NAME)) {
		m_config_dialog->setActiveConfig(property->items[0].text.value);
		m_config_dialog->setState(property->state);
	}

	// Imager Agent
	if (client_match_device_property(property, selected_agent, CCD_LOCAL_MODE_PROPERTY_NAME)) {
		update_ccd_local_mode(this, property);
		QtConcurrent::run(QThreadPool::globalInstance(), [=]() {
			init_ccd_localmode_property(selected_agent);
		});
	}
	if (client_match_device_property(property, selected_agent, FILTER_CCD_LIST_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_camera_select);
		add_items_to_sequence_model(property, SC_SELECT_IMAGER_CAMERA, 0);
		if (indigo_get_switch(property, "NONE")) {
			m_exposure_progress->setRange(0, 1);
			m_exposure_progress->setValue(0);
			m_exposure_progress->setFormat("Exposure: Idle");
			m_process_progress->setRange(0, 1);
			m_process_progress->setValue(0);
			m_process_progress->setFormat("Process: Idle");
			m_focusing_progress->setRange(0, 1);
			m_focusing_progress->setValue(0);
			m_focusing_progress->setFormat("Focusing: Idle");
			set_enabled(m_preview_button, true);
			set_widget_state(m_preview_button, INDIGO_OK_STATE);
			set_enabled(m_exposure_button, true);
			set_widget_state(m_exposure_button, INDIGO_OK_STATE);
			m_exposure_button->setIcon(QIcon(":resource/record.png"));
			set_enabled(m_seq_start_button, true);
			set_widget_state(m_seq_start_button, INDIGO_OK_STATE);
			m_seq_start_button->setIcon(QIcon(":resource/record.png"));

			set_enabled(m_focusing_button, true);
			set_widget_state(m_focusing_button, INDIGO_OK_STATE);
			set_enabled(m_focusing_preview_button, true);
			set_widget_state(m_focusing_preview_button, INDIGO_OK_STATE);
		}
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_DISK_USAGE_PROPERTY_NAME)) {
		change_server_disk_usage(this, property);
	}
	if (client_match_device_property(property, selected_agent, FILTER_WHEEL_LIST_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_wheel_select);
		add_items_to_sequence_model(property, SC_SELECT_FILTER_WHEEL, 0);
	}
	if (client_match_device_property(property, selected_agent, FILTER_FOCUSER_LIST_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_focuser_select);
		add_items_to_sequence_model(property, SC_SELECT_FOCUSER, 0);
	}
	if (client_match_device_property(property, selected_agent, CCD_MODE_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_frame_size_select);
		add_items_to_sequence_model(property, SC_SELECT_CAMERA_MODE, 0);
	}
	if (client_match_device_property(property, selected_agent, CCD_IMAGE_FORMAT_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_frame_format_select);
		add_items_to_sequence_model(property, SC_SELECT_IMAGE_FORMAT, 0);
	}
	if (client_match_device_property(property, selected_agent, CCD_FRAME_TYPE_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_frame_type_select);
		add_items_to_sequence_model(property, SC_SELECT_FRAME_TYPE, 0);
		for (int i = 0; i < property->count; i++) {
			if (property->items[i].sw.value) {
				m_fn_ctx.frame_type = QString(property->items[i].label);
				break;
			}
		}
	}
	if (client_match_device_property(property, selected_agent, AGENT_PROCESS_FEATURES_PROPERTY_NAME)) {
		update_agent_process_features(this, property);
		update_agent_imager_meridian_flip_label(this, property);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_POSITION_PROPERTY_NAME)) {
		update_focuser_poition(this, property, true);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_STEPS_PROPERTY_NAME)) {
		update_focuser_poition(this, property);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_REVERSE_MOTION_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_focuser_reverse_select);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_TEMPERATURE_PROPERTY_NAME)) {
		update_focuser_temperature(this, property);
		m_temperature_compensation_frame->setHidden(false);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_MODE_PROPERTY_NAME)) {
		update_focuser_mode(this, property);
		m_temperature_compensation_frame->setHidden(false);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_COMPENSATION_PROPERTY_NAME)) {
		update_focuser_temperature_compensation_steps(this, property);
		m_temperature_compensation_frame->setHidden(false);
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_SELECTION_PROPERTY_NAME)) {
		update_imager_selection_property(this, property);
		set_enabled(m_focuser_subframe_select, true);

		// change sugframe only if it is different from current
		int current_subframe = 0;
		for (int i = 0; i < property->count; i++) {
			if (client_match_item(&property->items[i], AGENT_IMAGER_SELECTION_SUBFRAME_ITEM_NAME)) {
				current_subframe = (int)property->items[i].number.value;
			}
		}
		if (m_focuser_subframe_select->currentIndex() * 5 != current_subframe) {
			QtConcurrent::run(QThreadPool::globalInstance(), [=]() {
				change_focuser_subframe(selected_agent);
			});
		}
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_FOCUS_PROPERTY_NAME)) {
		update_focus_setup_property(this, property);
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_FOCUS_ESTIMATOR_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_focus_estimator_select);
		update_focus_estimator_property(this, property);
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_FOCUS_FAILURE_PROPERTY_NAME)) {
		update_focus_failreturn(this, property);
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_BATCH_PROPERTY_NAME)) {
		/* do not update controls if AGENT_IMAGER_BATCH_PROPERTY is already defned */
		indigo_property *p = properties.get(property->device, AGENT_IMAGER_BATCH_PROPERTY_NAME);
		if (!p) update_agent_imager_batch_property(this, property);
		update_agent_imager_batch_dithering(this, property);
		update_agent_imager_meridian_flip_label(this, property);
	}
	if (client_match_device_property(property, selected_agent, CCD_FRAME_PROPERTY_NAME)) {
		update_ccd_frame_property(this, property, true);
	}
	if (client_match_device_property(property, selected_agent, AGENT_WHEEL_FILTER_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_filter_select);
		add_items_to_sequence_model(property, SC_SELECT_FILTER, 0);
		for (int i = 0; i < property->count; i++) {
			if (property->items[i].sw.value) {
				m_fn_ctx.filter_name = QString(property->items[i].label);
				break;
			}
		}
	}
	if (client_match_device_property(property, selected_agent, AGENT_PAUSE_PROCESS_PROPERTY_NAME)) {
		update_agent_imager_pause_process_property(this, property, m_pause_button);
		// a resumed batch runs again with its next exposure, the statistics tell it
		if (agent_paused(property)) m_batch_running = false;
	}
	if (client_match_device_property(property, selected_agent, AGENT_ABORT_PROCESS_PROPERTY_NAME)) {
		set_widget_state(m_abort_exposure_button, property->state);
		set_widget_state(m_focusing_abort_button, property->state);
	}
	if (client_match_device_property(property, selected_agent, CCD_COOLER_PROPERTY_NAME)) {
		update_cooler_onoff(this, property);
	}
	if (client_match_device_property(property, selected_agent, CCD_COOLER_POWER_PROPERTY_NAME)) {
		update_cooler_power(this, property);
	}
	if (client_match_device_property(property, selected_agent, CCD_TEMPERATURE_PROPERTY_NAME)) {
		update_ccd_temperature(this, property, m_current_temp, m_set_temp, true);
		for(int i = 0; i < property->count; i++) {
			if (client_match_item(&property->items[i], CCD_TEMPERATURE_ITEM_NAME)) {
				SequenceItemModel::instance().setNumericRange(SC_ENABLE_COOLER, 0, property->items[i].number.min, property->items[i].number.max);
				SequenceItemModel::instance().setNumericIncrement(SC_ENABLE_COOLER, 0, property->items[i].number.step);
				m_fn_ctx.set_temp = property->items[i].number.target;
				m_fn_ctx.cooler_controls_available = (property->perm != INDIGO_RO_PERM);
			}
		}
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_STATS_PROPERTY_NAME) ||
	    client_match_device_property(property, selected_agent, AGENT_START_PROCESS_PROPERTY_NAME)) {
		update_agent_imager_stats_property(this, property);
	}
	if (client_match_device_property(property, selected_agent, CCD_PREVIEW_PROPERTY_NAME)) {
		QtConcurrent::run(QThreadPool::globalInstance(), [=]() {
			change_agent_ccd_preview(selected_agent, conf.preview_mode > GUIDER_COARSE_PREVIEW);
		});
	}
	if (client_match_device_property(property, selected_agent, CCD_EXPOSURE_PROPERTY_NAME)) {
		define_ccd_exposure_property(this, property);
		indigo_property *p = properties.get(property->device, AGENT_START_PROCESS_PROPERTY_NAME);
		if (!IndigoClient::instance().is_exposing(property->device) && p && p->state != INDIGO_BUSY_STATE ) {
			update_ccd_exposure(this, property);
		}
	}
	if (client_match_device_property(property, selected_agent, CCD_GAIN_PROPERTY_NAME) ||
	    client_match_device_property(property, selected_agent, CCD_OFFSET_PROPERTY_NAME)) {
		update_agent_imager_gain_offset_property(this, property);
	}
	if (client_match_device_property(property, selected_agent, CCD_BIN_PROPERTY_NAME)) {
		update_agent_imager_binning_property(this, property);
	}

	// Scripting Agent
	if (client_match_device_property(property, selected_scripting_agent, "SEQUENCE_STATE")) {
		if (property->state == INDIGO_BUSY_STATE && is_ain_sequence(property->device)) {
			// On reconnect: if the editor is empty, or if the local script matches the server's
			// script, load the sequence from the server so running state is shown correctly.
			// If the editor has different (locally edited) content, leave it untouched.
			bool should_load = (m_sequence_editor2->itemCount() == 0);
			if (!should_load) {
				// Fetch remote script and compare with local content
				char sequence_script[INDIGO_NAME_SIZE] = {0};
				indigo_property *sp = nullptr;
				for (int i = 0; i < 32; i++) {
					snprintf(sequence_script, sizeof(sequence_script), AGENT_SCRIPTING_SCRIPT_PROPERTY_NAME, i);
					sp = properties.get(selected_scripting_agent, sequence_script);
					if (sp && !strcmp(sp->label, AIN_SEQUENCE_NAME)) break;
					sp = nullptr;
				}
				if (sp) {
					QString remote_script;
					for (int i = 0; i < sp->count; i++) {
						if (client_match_item(&sp->items[i], AGENT_SCRIPTING_SCRIPT_ITEM_NAME)) {
							remote_script = indigo_get_text_item_value(&sp->items[i]);
							break;
						}
					}
					should_load = (m_sequence_editor2->makeScriptFromView().trimmed() == remote_script.trimmed());
				}
			}
			if (should_load) {
				on_request_sequence();
			}
		}
		update_scripting_sequence_state(this, property);
	}
	if (client_match_device_property(property, selected_scripting_agent, "LOOP_0") ||
	    client_match_device_property(property, selected_scripting_agent, "SEQUENCE_STEP_STATE") ||
	    client_match_device_property(property, selected_scripting_agent, "SEQUENCE_NAME")) {
		update_scripting_sequence_state(this, property);
	}
	if (client_match_device_property(property, selected_scripting_agent, "FLIPPER_STATE")) {
		update_agent_imager_meridian_flip_label(this, property);
	}
	if (client_match_device_property(property, selected_scripting_agent, AGENT_SCRIPTING_ON_LOAD_SCRIPT_PROPERTY_NAME)) {
		// new scripts and AinSequence should not be added to auto start by default
		handle_scripting_on_load_script(this, property);
	}
	if (client_match_device_property(property, selected_scripting_agent, AGENT_PAUSE_PROCESS_PROPERTY_NAME)) {
		update_agent_imager_pause_process_property(this, property, m_seq_pause_button);
	}
	if (client_match_device_property(property, selected_scripting_agent, AGENT_ABORT_PROCESS_PROPERTY_NAME) ) {
		set_widget_state(m_seq_abort_button, property->state);
	}

	// Guider Agent
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_DITHERING_STRATEGY_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_dither_strategy_select);
	}
	if (client_match_device_property(property, selected_guider_agent, CCD_PREVIEW_PROPERTY_NAME)) {
		QtConcurrent::run(QThreadPool::globalInstance(), [=]() {
			change_agent_ccd_preview(selected_guider_agent, (bool)conf.preview_mode > NO_PREVIEWS);
		});
	}
	if (client_match_device_property(property, selected_guider_agent, CCD_MODE_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_guider_frame_size_select);
	}
	if (client_match_device_property(property, selected_guider_agent, CCD_LENS_PROPERTY_NAME)) {
		update_agent_guider_focal_length_property(this, property);
	}
	/* The imager camera optics are what the dome view draws on the mount. */
	if (client_match_device_property(property, selected_agent, CCD_LENS_PROPERTY_NAME)) {
		update_dome_view_optics(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, CCD_JPEG_SETTINGS_PROPERTY_NAME)) {
		// Nothing to do here for now
	}
	if (client_match_device_property(property, selected_guider_agent, FILTER_CCD_LIST_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_guider_camera_select);
		if (indigo_get_switch(property, "NONE")) {
			set_enabled(m_guider_calibrate_button, true);
			set_widget_state(m_guider_calibrate_button, INDIGO_OK_STATE);
			set_enabled(m_guider_guide_button, true);
			set_widget_state(m_guider_guide_button, INDIGO_OK_STATE);
			set_enabled(m_guider_preview_button, true);
			set_widget_state(m_guider_preview_button, INDIGO_OK_STATE);
		}
		add_items_to_sequence_model(property, SC_SELECT_GUIDER_CAMERA, 0);
	}
	if (client_match_device_property(property, selected_guider_agent, FILTER_GUIDER_LIST_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_guider_select);
		add_items_to_sequence_model(property, SC_SELECT_GUIDER, 0);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_SELECTION_PROPERTY_NAME)) {
		update_guider_selection_property(this, property);
		set_enabled(m_guider_subframe_select, true);
		// change sugframe only if it is different from current
		int current_subframe = 0;
		for (int i = 0; i < property->count; i++) {
			if (client_match_item(&property->items[i], AGENT_GUIDER_SELECTION_SUBFRAME_ITEM_NAME)) {
				current_subframe = (int)property->items[i].number.value;
			}
		}
		if (m_guider_subframe_select->currentIndex() * 5 != current_subframe) {
			QtConcurrent::run(QThreadPool::globalInstance(), [=]() {
				change_guider_agent_subframe(selected_guider_agent);
			});
		}
		configure_guider_overlays(this, property->device, nullptr);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_STATS_PROPERTY_NAME)) {
		update_guider_stats(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_DETECTION_MODE_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_detection_mode_select);
		configure_guider_overlays(this, property->device, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_DEC_MODE_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_dec_guiding_select);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_CORRECTION_MODE_RA_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_ra_correction_mode_select);
		update_guider_correction_property(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_CORRECTION_MODE_DEC_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_dec_correction_mode_select);
		update_guider_correction_property(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_SETTINGS_PROPERTY_NAME)) {
		update_guider_settings(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_FLIP_REVERSES_DEC_PROPERTY_NAME)) {
		update_guider_reverse_dec(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_APPLY_DEC_BACKLASH_PROPERTY_NAME)) {
		update_guider_apply_dec_backlash(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_START_PROCESS_PROPERTY_NAME)) {
		agent_guider_start_process_change(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, CCD_GAIN_PROPERTY_NAME) ||
	    client_match_device_property(property, selected_guider_agent, CCD_OFFSET_PROPERTY_NAME)) {
		update_agent_guider_gain_offset_property(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_ABORT_PROCESS_PROPERTY_NAME)) {
		set_widget_state(m_guider_stop_button , property->state);
	}

	// Mount agent
	if (client_match_device_property(property, selected_mount_agent, AGENT_ABORT_PROCESS_PROPERTY_NAME)) {
		set_widget_state(m_mount_abort_button, property->state);
	}
	if (client_match_device_property(property, selected_mount_agent, FILTER_MOUNT_LIST_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_mount_select);
		add_items_to_sequence_model(property, SC_SELECT_MOUNT, 0);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_EQUATORIAL_COORDINATES_PROPERTY_NAME)) {
		update_mount_ra_dec(this, property, true);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_HORIZONTAL_COORDINATES_PROPERTY_NAME)) {
		update_mount_az_alt(this, property);
		update_dome_view_telescope(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_LST_TIME_PROPERTY_NAME)) {
		update_mount_lst(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, AGENT_MOUNT_DISPLAY_COORDINATES_PROPERTY_NAME)) {
		update_mount_display_coordinates(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_PARK_PROPERTY_NAME)) {
		update_mount_park(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_HOME_PROPERTY_NAME)) {
		update_mount_home(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_TRACKING_PROPERTY_NAME)) {
		update_mount_track(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_SLEW_RATE_PROPERTY_NAME)) {
		update_mount_slew_rates(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_SIDE_OF_PIER_PROPERTY_NAME)) {
		update_mount_side_of_pier(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, FILTER_GPS_LIST_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_mount_gps_select);
		add_items_to_sequence_model(property, SC_SELECT_GPS, 0);
	}
	if (client_match_device_property(property, selected_mount_agent, FILTER_JOYSTICK_LIST_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_mount_joystick_select);
	}
	QString geographic_coords_property = QString("GPS_") + QString(GEOGRAPHIC_COORDINATES_PROPERTY_NAME);
	if (client_match_device_property(property, selected_mount_agent, geographic_coords_property.toUtf8().constData())) {
		update_mount_gps_lon_lat_elev(this, property);
	}
	QString utc_time_property = QString("GPS_") + QString(UTC_TIME_PROPERTY_NAME);
	if (client_match_device_property(property, selected_mount_agent, utc_time_property.toUtf8().constData())) {
		update_mount_gps_utc(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, GPS_STATUS_PROPERTY_NAME)) {
		update_mount_gps_status(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, AGENT_SITE_DATA_SOURCE_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_mount_coord_source_select);
		if(indigo_get_switch(property, AGENT_SITE_DATA_SOURCE_HOST_ITEM_NAME)) {
			set_enabled(m_mount_lon_input, true);
			set_enabled(m_mount_lat_input, true);
		} else {
			set_enabled(m_mount_lon_input, false);
			set_enabled(m_mount_lat_input, false);
		}
	}
	if (client_match_device_property(property, selected_mount_agent, GEOGRAPHIC_COORDINATES_PROPERTY_NAME)) {
		update_mount_lon_lat(this, property);
		update_dome_view_latitude(this, property);
	}
	utc_time_property = QString("MOUNT_") + QString(UTC_TIME_PROPERTY_NAME);
	if (client_match_device_property(property, selected_mount_agent, utc_time_property.toUtf8().constData())) {
		update_mount_utc(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, AGENT_SET_HOST_TIME_PROPERTY_NAME)) {
		update_mount_agent_sync_time(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, FILTER_ROTATOR_LIST_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_rotator_select);
		add_items_to_sequence_model(property, SC_SELECT_ROTATOR, 0);
	}
	if (client_match_device_property(property, selected_mount_agent, FILTER_DOME_LIST_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_dome_select);
		add_items_to_sequence_model(property, SC_SELECT_DOME, 0);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_DIMENSION_PROPERTY_NAME)) {
		update_dome_dimensions(this, property);
		update_dome_view_type(this);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_HORIZONTAL_COORDINATES_PROPERTY_NAME)) {
		update_dome_azimuth(this, property, true);
		update_dome_view_type(this);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_SHUTTER_PROPERTY_NAME)) {
		update_dome_shutter(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_PARK_PROPERTY_NAME)) {
		update_dome_park(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_STEPS_PROPERTY_NAME)) {
		update_dome_steps(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_SLAVING_PROPERTY_NAME) ||
	    client_match_device_property(property, selected_mount_agent, AGENT_PROCESS_FEATURES_PROPERTY_NAME)) {
		update_dome_slaving(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, ROTATOR_POSITION_PROPERTY_NAME)) {
		update_rotator_poition(this, property, true);
	}
	if (client_match_device_property(property, selected_mount_agent, ROTATOR_RELATIVE_MOVE_PROPERTY_NAME)) {
		update_rotator_poition(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, ROTATOR_DIRECTION_PROPERTY_NAME)) {
		update_rotator_reverse(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, AGENT_FIELD_DEROTATION_PROPERTY_NAME) ||
	    client_match_device_property(property, selected_mount_agent, AGENT_PROCESS_FEATURES_PROPERTY_NAME)) {
		update_rotator_derotation(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, AGENT_MOUNT_STATE_PROPERTY_NAME)) {
		update_rotator_derotation_status(this, property);
		update_dome_slaving_status(this, property);
	}

	// Solver Agent
	if (client_match_device_property(property, selected_solver_agent, FILTER_RELATED_AGENT_LIST_PROPERTY_NAME)) {
		m_solver_source_select1->blockSignals(true);
		m_solver_source_select2->blockSignals(true);
		m_solver_source_select3->blockSignals(true);
		add_items_to_combobox_filtered(this, property, "Imager Agent", m_solver_source_select1);
		add_items_to_combobox_filtered(this, property, "Guider Agent", m_solver_source_select1, true);
		if (properties.get(property->device, AGENT_PLATESOLVER_IMAGE_PROPERTY_NAME))
			add_combobox_item(m_solver_source_select1, "Upload File", AGENT_PLATESOLVER_IMAGE_PROPERTY_NAME);
		add_items_to_combobox_filtered(this, property, "Imager Agent", m_solver_source_select2);
		add_items_to_combobox_filtered(this, property, "Guider Agent", m_solver_source_select2, true);
		add_items_to_combobox_filtered(this, property, "Imager Agent", m_solver_source_select3);
		add_items_to_combobox_filtered(this, property, "Guider Agent", m_solver_source_select3, true);
		set_combobox_current_text(m_solver_source_select1, conf.solver_image_source1);
		set_combobox_current_text(m_solver_source_select2, conf.solver_image_source2);
		set_combobox_current_text(m_solver_source_select3, conf.solver_image_source3);
		m_solver_source_select1->blockSignals(false);
		m_solver_source_select2->blockSignals(false);
		m_solver_source_select3->blockSignals(false);
		set_enabled(m_solver_exposure1, true);
		set_enabled(m_solver_exposure2, true);
		//set_enabled(m_solver_exposure3, true);
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_FILTER_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_solver_filter_select);
		add_items_to_sequence_model(property, SC_SET_SOLVER_FILTER, 0);
		// only "Current filter" without an Imager Agent with a wheel
		set_enabled(m_solver_filter_select, property->count > 1);
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_IMAGE_PROPERTY_NAME)) {
		m_solver_source_select1->blockSignals(true);
		add_combobox_item(m_solver_source_select1, "Upload File", AGENT_PLATESOLVER_IMAGE_PROPERTY_NAME);
		set_combobox_current_text(m_solver_source_select1, conf.solver_image_source1);
		m_solver_source_select1->blockSignals(false);
		set_enabled(m_solver_exposure1, true);
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_SOLVE_IMAGES_PROPERTY_NAME)) {
		QtConcurrent::run(QThreadPool::globalInstance(), [=]() {
			m_property_mutex.lock();
			//clear_solver_agent_releated_agents(selected_solver_agent); // Should be removed in the futue
			disable_auto_solving(selected_solver_agent);
			m_property_mutex.unlock();
		});
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_WCS_PROPERTY_NAME)) {
		update_solver_agent_wcs(this, property);
		indigo_property *p = properties.get(property->device, AGENT_PLATESOLVER_PA_STATE_PROPERTY_NAME);
		if ((property->state == INDIGO_ALERT_STATE || property->state == INDIGO_OK_STATE) && (p == nullptr || p->state != INDIGO_BUSY_STATE)) {
			QtConcurrent::run(QThreadPool::globalInstance(), [=]() {
				m_property_mutex.lock();
				//clear_solver_agent_releated_agents(selected_solver_agent); // Should be removed in the futue
				disable_auto_solving(selected_solver_agent);
				m_property_mutex.unlock();
			});
		}
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_HINTS_PROPERTY_NAME)) {
		update_solver_agent_hints(this, property);
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_PA_SETTINGS_PROPERTY_NAME)) {
		update_solver_agent_pa_settings(this, property);
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_PA_STATE_PROPERTY_NAME)) {
		set_enabled(m_mount_pa_stop_button, true);
		int state = update_solver_agent_pa_error(this, property);
		if (property->state != INDIGO_BUSY_STATE && state == 0) {
			QtConcurrent::run(QThreadPool::globalInstance(), [=]() {
				m_property_mutex.lock();
				//clear_solver_agent_releated_agents(selected_solver_agent); // Should be removed in the futue
				disable_auto_solving(selected_solver_agent);
				m_property_mutex.unlock();
			});
		}
	}
}

void ImagerWindow::on_property_define(indigo_property* property, char *message) {
	if (m_scheduler->wantsProperty(property->device, property->name)) {
		scheduler_property_define(property);
	}
	property_define(property, message);
	properties.create(property);

	// LOAD of a driver DRIVERS does not list redefines DRIVERS instead of updating it
	if (!strncmp(property->device, "Server", 6) && !strcmp(property->name, "DRIVERS")) {
		update_solver_switch(property);
	}

	// a loaded solver agent gets the relations back and offers the filters of the restored Solver tab source - after the cache has the list,
	// without them a flip or a solver step of a running batch or sequence fails. The agent relates the mount back, relations are symmetric.
	char selected_solver_agent[INDIGO_VALUE_SIZE] = {0};
	if (get_selected_solver_agent(selected_solver_agent) &&
	    client_match_device_property(property, selected_solver_agent, FILTER_RELATED_AGENT_LIST_PROPERTY_NAME)) {
		QtConcurrent::run(QThreadPool::globalInstance(), [=]() {
			m_property_mutex.lock();
			char selected_mount_agent[INDIGO_NAME_SIZE] = {0};
			char selected_imager_agent[INDIGO_NAME_SIZE] = {0};
			char selected_scripting_agent[INDIGO_NAME_SIZE] = {0};
			get_selected_mount_agent(selected_mount_agent);
			get_selected_imager_agent(selected_imager_agent);
			get_selected_scripting_agent(selected_scripting_agent);
			if (selected_mount_agent[0] != '\0') {
				set_related_agent(selected_solver_agent, selected_mount_agent);
			}
			// a running sequence solves the images of the Imager Agent, see exposure_start_stop()
			indigo_property *sequence = properties.get(selected_scripting_agent, "SEQUENCE_STATE");
			if (sequence && sequence->state == INDIGO_BUSY_STATE && selected_imager_agent[0] != '\0') {
				set_related_solver_agent(selected_imager_agent);
			} else {
				apply_solver_source_relation();
			}
			m_property_mutex.unlock();
		});
	}
}


void ImagerWindow::on_property_change(indigo_property* property, char *message) {
	Q_UNUSED(message);
	if (m_scheduler->wantsProperty(property->device, property->name)) {
		scheduler_property_change(property);
	}
	if (!strncmp(property->device, "Server", 6) && !strcmp(property->name, "DRIVERS")) {
		update_solver_switch(property);
	}
	char selected_agent[INDIGO_VALUE_SIZE] = {0};
	char selected_guider_agent[INDIGO_VALUE_SIZE] = {0};
	char selected_mount_agent[INDIGO_VALUE_SIZE] = {0};
	char selected_solver_agent[INDIGO_VALUE_SIZE] = {0};
	char selected_config_agent[INDIGO_VALUE_SIZE] = {0};
	char selected_scripting_agent[INDIGO_VALUE_SIZE] = {0};

	indigo_debug("[PROPERTY CHANGE] %s(): %s.%s\n", __FUNCTION__, property->device, property->name);

	if ((!strncmp(property->device, "Configuration agent", 19) || !strncmp(property->device, "Configuration Agent", 19)) &&
	   (!strcmp(property->name, AGENT_CONFIG_SETUP_PROPERTY_NAME))) {
		ConfigItem configItem;
		populateConfigItem(property, configItem);
		m_config_dialog->addAgent(configItem);
	}
	if (
		(!get_selected_imager_agent(selected_agent) || strncmp(property->device, "Imager Agent", 12)) &&
		(!get_selected_guider_agent(selected_guider_agent) || strncmp(property->device, "Guider Agent", 12)) &&
		(!get_selected_mount_agent(selected_mount_agent) || strncmp(property->device, "Mount Agent", 11)) &&
		(!get_selected_solver_agent(selected_solver_agent) || !is_solver_agent(property->device)) &&
		(!get_selected_scripting_agent(selected_scripting_agent) || strncmp(property->device, "Scripting Agent", 15)) &&
		!get_selected_config_agent(selected_config_agent) &&
		strncmp(property->device, "Configuration agent", 19) &&
		strncmp(property->device, "Configuration Agent", 19)
	) {
		return;
	}
	// Config Agent
	if (client_match_device_property(property, selected_config_agent, AGENT_CONFIG_LAST_CONFIG_PROPERTY_NAME)) {
		m_config_dialog->setActiveConfig(property->items[0].text.value);
		m_config_dialog->setState(property->state);
	}

	// Imager Agent
	if (client_match_device_property(property, selected_agent, CCD_IMAGE_FILE_PROPERTY_NAME)) {
		update_ccd_image_file(this, property);
	}
	if (client_match_device_property(property, selected_agent, CCD_LOCAL_MODE_PROPERTY_NAME)) {
		update_ccd_local_mode(this, property);
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_DISK_USAGE_PROPERTY_NAME)) {
		change_server_disk_usage(this, property);
	}
	if (client_match_device_property(property, selected_agent, FILTER_CCD_LIST_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_camera_select);
	}
	if (client_match_device_property(property, selected_agent, FILTER_WHEEL_LIST_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_wheel_select);
	}
	if (client_match_device_property(property, selected_agent, FILTER_FOCUSER_LIST_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_focuser_select);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_POSITION_PROPERTY_NAME)) {
		update_focuser_poition(this, property);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_STEPS_PROPERTY_NAME)) {
		update_focuser_poition(this, property);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_REVERSE_MOTION_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_focuser_reverse_select);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_TEMPERATURE_PROPERTY_NAME)) {
		update_focuser_temperature(this, property);
		m_temperature_compensation_frame->setHidden(false);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_MODE_PROPERTY_NAME)) {
		update_focuser_mode(this, property);
		m_temperature_compensation_frame->setHidden(false);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_COMPENSATION_PROPERTY_NAME)) {
		update_focuser_temperature_compensation_steps(this, property);
		m_temperature_compensation_frame->setHidden(false);
	}
	if (client_match_device_property(property, selected_agent, CCD_MODE_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_frame_size_select);
	}
	if (client_match_device_property(property, selected_agent, CCD_IMAGE_FORMAT_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_frame_format_select);
	}
	if (client_match_device_property(property, selected_agent, CCD_FRAME_TYPE_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_frame_type_select);
		for (int i = 0; i < property->count; i++) {
			if (property->items[i].sw.value) {
				m_fn_ctx.frame_type = QString(property->items[i].label);
				break;
			}
		}
	}
	if (client_match_device_property(property, selected_agent, AGENT_PROCESS_FEATURES_PROPERTY_NAME)) {
		update_agent_process_features(this, property);
		update_agent_imager_meridian_flip_label(this, property);
	}
	if (client_match_device_property(property, selected_agent, AGENT_WHEEL_FILTER_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_filter_select);
		for (int i = 0; i < property->count; i++) {
			if (property->items[i].sw.value) {
				m_fn_ctx.filter_name = QString(property->items[i].label);
				break;
			}
		}
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_SELECTION_PROPERTY_NAME)) {
		update_imager_selection_property(this, property);
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_FOCUS_PROPERTY_NAME)) {
		update_focus_setup_property(this, property);
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_FOCUS_ESTIMATOR_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_focus_estimator_select);
		update_focus_estimator_property(this, property);
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_FOCUS_FAILURE_PROPERTY_NAME)) {
		update_focus_failreturn(this, property);
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_BATCH_PROPERTY_NAME)) {
		//update_agent_imager_batch_property(this, property);
		update_agent_imager_batch_dithering(this, property);
		update_agent_imager_meridian_flip_label(this, property);
		// Update exposure time in filename context without disturbing the UI spinbox
		for (int i = 0; i < property->count; i++) {
			if (client_match_item(&property->items[i], AGENT_IMAGER_BATCH_EXPOSURE_ITEM_NAME)) {
				m_fn_ctx.exposure_time = property->items[i].number.value;
				break;
			}
		}
	}
	if (client_match_device_property(property, selected_agent, CCD_EXPOSURE_PROPERTY_NAME)) {
		indigo_property *p = properties.get(property->device, AGENT_START_PROCESS_PROPERTY_NAME);
		if (!IndigoClient::instance().is_exposing(property->device) && p && p->state != INDIGO_BUSY_STATE ) {
			update_ccd_exposure(this, property);
		}
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_STATS_PROPERTY_NAME) ||
	    client_match_device_property(property, selected_agent, AGENT_START_PROCESS_PROPERTY_NAME)) {
		update_agent_imager_stats_property(this, property);
	}
	if (client_match_device_property(property, selected_agent, CCD_FRAME_PROPERTY_NAME)) {
		update_ccd_frame_property(this, property, false);
	}
	if (client_match_device_property(property, selected_agent, AGENT_PAUSE_PROCESS_PROPERTY_NAME)) {
		update_agent_imager_pause_process_property(this, property, m_pause_button);
		// a resumed batch runs again with its next exposure, the statistics tell it
		if (agent_paused(property)) m_batch_running = false;
	}
	if (client_match_device_property(property, selected_agent, CCD_COOLER_PROPERTY_NAME)) {
		update_cooler_onoff(this, property);
	}
	if (client_match_device_property(property, selected_agent, CCD_COOLER_POWER_PROPERTY_NAME)) {
		update_cooler_power(this, property);
	}
	if (client_match_device_property(property, selected_agent, CCD_TEMPERATURE_PROPERTY_NAME)) {
		update_ccd_temperature(this, property, m_current_temp, m_set_temp);
		for (int i = 0; i < property->count; i++) {
			if (client_match_item(&property->items[i], CCD_TEMPERATURE_ITEM_NAME)) {
				m_fn_ctx.set_temp = property->items[i].number.target;
				m_fn_ctx.cooler_controls_available = (property->perm != INDIGO_RO_PERM);
				break;
			}
		}
	}
	if (client_match_device_property(property, selected_agent, CCD_GAIN_PROPERTY_NAME) ||
	    client_match_device_property(property, selected_agent, CCD_OFFSET_PROPERTY_NAME)) {
		update_agent_imager_gain_offset_property(this, property);
	}
	if (client_match_device_property(property, selected_agent, CCD_BIN_PROPERTY_NAME)) {
		update_agent_imager_binning_property(this, property);
	}
	if (client_match_device_property(property, selected_agent, AGENT_ABORT_PROCESS_PROPERTY_NAME)) {
		set_widget_state(m_abort_exposure_button, property->state);
		set_widget_state(m_focusing_abort_button, property->state);
	}

	// Scripting Agent
	if (client_match_device_property(property, selected_scripting_agent, "SEQUENCE_STATE") ||
	    client_match_device_property(property, selected_scripting_agent, "LOOP_0") ||
	    client_match_device_property(property, selected_scripting_agent, "SEQUENCE_STEP_STATE") ||
	    client_match_device_property(property, selected_scripting_agent, "SEQUENCE_NAME")) {
		update_scripting_sequence_state(this, property);
	}
	if (client_match_device_property(property, selected_scripting_agent, AGENT_SCRIPTING_ON_LOAD_SCRIPT_PROPERTY_NAME)) {
		// new scripts and AinSequence should not be added to auto start by default
		handle_scripting_on_load_script(this, property);
	}
	if (client_match_device_property(property, selected_scripting_agent, AGENT_PAUSE_PROCESS_PROPERTY_NAME)) {
		update_agent_imager_pause_process_property(this, property, m_seq_pause_button);
	}
	if (client_match_device_property(property, selected_scripting_agent, AGENT_ABORT_PROCESS_PROPERTY_NAME) ) {
		set_widget_state(m_seq_abort_button, property->state);
	}

	// Guider Agent
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_DITHERING_STRATEGY_PROPERTY_NAME)) {
		add_items_to_combobox(this, property, m_dither_strategy_select);
	}
	if (client_match_device_property(property, selected_guider_agent, CCD_MODE_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_guider_frame_size_select);
	}
	if (client_match_device_property(property, selected_guider_agent, CCD_LENS_PROPERTY_NAME)) {
		update_agent_guider_focal_length_property(this, property);
	}
	/* The imager camera optics are what the dome view draws on the mount. */
	if (client_match_device_property(property, selected_agent, CCD_LENS_PROPERTY_NAME)) {
		update_dome_view_optics(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, FILTER_CCD_LIST_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_guider_camera_select);
	}
	if (client_match_device_property(property, selected_guider_agent, FILTER_GUIDER_LIST_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_guider_select);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_SELECTION_PROPERTY_NAME)) {
		update_guider_selection_property(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_STATS_PROPERTY_NAME)) {
		update_guider_stats(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_DETECTION_MODE_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_detection_mode_select);
		configure_guider_overlays(this, property->device, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_DEC_MODE_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_dec_guiding_select);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_CORRECTION_MODE_RA_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_ra_correction_mode_select);
		update_guider_correction_property(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_CORRECTION_MODE_DEC_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_dec_correction_mode_select);
		update_guider_correction_property(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_SETTINGS_PROPERTY_NAME)) {
		update_guider_settings(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_FLIP_REVERSES_DEC_PROPERTY_NAME)) {
		update_guider_reverse_dec(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_APPLY_DEC_BACKLASH_PROPERTY_NAME)) {
		update_guider_apply_dec_backlash(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_START_PROCESS_PROPERTY_NAME)) {
		agent_guider_start_process_change(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, CCD_GAIN_PROPERTY_NAME) ||
	    client_match_device_property(property, selected_guider_agent, CCD_OFFSET_PROPERTY_NAME)) {
		update_agent_guider_gain_offset_property(this, property);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_ABORT_PROCESS_PROPERTY_NAME)) {
		set_widget_state(m_guider_stop_button , property->state);
	}

	// Mount Agent
	if (client_match_device_property(property, selected_mount_agent, AGENT_ABORT_PROCESS_PROPERTY_NAME)) {
		set_widget_state(m_mount_abort_button, property->state);
	}
	if (client_match_device_property(property, selected_mount_agent, FILTER_MOUNT_LIST_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_mount_select);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_EQUATORIAL_COORDINATES_PROPERTY_NAME)) {
		update_mount_ra_dec(this, property);
		// Reset live stack when the mount starts slewing (new field after goto).
		static bool mount_was_slewing = false;
		if (property->state == INDIGO_BUSY_STATE) {
			if (!mount_was_slewing) {
				reset_live_stack();
			}
			mount_was_slewing = true;
		} else {
			mount_was_slewing = false;
		}
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_HORIZONTAL_COORDINATES_PROPERTY_NAME)) {
		update_mount_az_alt(this, property);
		update_dome_view_telescope(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_LST_TIME_PROPERTY_NAME)) {
		update_mount_lst(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, AGENT_MOUNT_DISPLAY_COORDINATES_PROPERTY_NAME)) {
		update_mount_display_coordinates(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_PARK_PROPERTY_NAME)) {
		update_mount_park(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_HOME_PROPERTY_NAME)) {
		update_mount_home(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_TRACKING_PROPERTY_NAME)) {
		update_mount_track(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_SLEW_RATE_PROPERTY_NAME)) {
		update_mount_slew_rates(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_SIDE_OF_PIER_PROPERTY_NAME)) {
		update_mount_side_of_pier(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, FILTER_GPS_LIST_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_mount_gps_select);
	}
	if (client_match_device_property(property, selected_mount_agent, FILTER_JOYSTICK_LIST_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_mount_joystick_select);
	}
	QString geographic_coords_property = QString("GPS_") + QString(GEOGRAPHIC_COORDINATES_PROPERTY_NAME);
	if (client_match_device_property(property, selected_mount_agent, geographic_coords_property.toUtf8().constData())) {
		update_mount_gps_lon_lat_elev(this, property);
	}
	QString utc_time_property = QString("GPS_") + QString(UTC_TIME_PROPERTY_NAME);
	if (client_match_device_property(property, selected_mount_agent, utc_time_property.toUtf8().constData())) {
		update_mount_gps_utc(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, GPS_STATUS_PROPERTY_NAME)) {
		update_mount_gps_status(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, AGENT_SITE_DATA_SOURCE_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_mount_coord_source_select);
		if(indigo_get_switch(property, AGENT_SITE_DATA_SOURCE_HOST_ITEM_NAME)) {
			set_enabled(m_mount_lon_input, true);
			set_enabled(m_mount_lat_input, true);
		} else {
			set_enabled(m_mount_lon_input, false);
			set_enabled(m_mount_lat_input, false);
		}
	}
	if (client_match_device_property(property, selected_mount_agent, GEOGRAPHIC_COORDINATES_PROPERTY_NAME)) {
		update_mount_lon_lat(this, property);
		update_dome_view_latitude(this, property);
	}
	utc_time_property = QString("MOUNT_") + QString(UTC_TIME_PROPERTY_NAME);
	if (client_match_device_property(property, selected_mount_agent, utc_time_property.toUtf8().constData())) {
		update_mount_utc(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, AGENT_SET_HOST_TIME_PROPERTY_NAME)) {
		update_mount_agent_sync_time(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, FILTER_ROTATOR_LIST_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_rotator_select);
	}
	if (client_match_device_property(property, selected_mount_agent, FILTER_DOME_LIST_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_dome_select);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_DIMENSION_PROPERTY_NAME)) {
		update_dome_dimensions(this, property);
		update_dome_view_type(this);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_HORIZONTAL_COORDINATES_PROPERTY_NAME)) {
		update_dome_azimuth(this, property);
		update_dome_view_type(this);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_SHUTTER_PROPERTY_NAME)) {
		update_dome_shutter(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_PARK_PROPERTY_NAME)) {
		update_dome_park(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_STEPS_PROPERTY_NAME)) {
		update_dome_steps(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_SLAVING_PROPERTY_NAME) ||
	    client_match_device_property(property, selected_mount_agent, AGENT_PROCESS_FEATURES_PROPERTY_NAME)) {
		update_dome_slaving(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, ROTATOR_POSITION_PROPERTY_NAME)) {
		update_rotator_poition(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, ROTATOR_RELATIVE_MOVE_PROPERTY_NAME)) {
		update_rotator_poition(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, ROTATOR_DIRECTION_PROPERTY_NAME)) {
		update_rotator_reverse(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, AGENT_FIELD_DEROTATION_PROPERTY_NAME) ||
	    client_match_device_property(property, selected_mount_agent, AGENT_PROCESS_FEATURES_PROPERTY_NAME)) {
		update_rotator_derotation(this, property);
	}
	if (client_match_device_property(property, selected_mount_agent, AGENT_MOUNT_STATE_PROPERTY_NAME)) {
		update_rotator_derotation_status(this, property);
		update_dome_slaving_status(this, property);
	}

	// Solver Agent
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_WCS_PROPERTY_NAME)) {
		update_solver_agent_wcs(this, property);
		indigo_property *p = properties.get(property->device, AGENT_PLATESOLVER_PA_STATE_PROPERTY_NAME);
		if ((property->state == INDIGO_ALERT_STATE || property->state == INDIGO_OK_STATE) && (p == nullptr || p->state != INDIGO_BUSY_STATE)) {
			QtConcurrent::run(QThreadPool::globalInstance(), [=]() {
				m_property_mutex.lock();
				//clear_solver_agent_releated_agents(selected_solver_agent); // Should be removed in the futue
				disable_auto_solving(selected_solver_agent);
				m_property_mutex.unlock();
			});
		}
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_HINTS_PROPERTY_NAME)) {
		update_solver_agent_hints(this, property);
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_PA_STATE_PROPERTY_NAME)) {
		set_enabled(m_mount_pa_stop_button, true);
		int state = update_solver_agent_pa_error(this, property);
		if (property->state != INDIGO_BUSY_STATE && state == 0) {
			QtConcurrent::run(QThreadPool::globalInstance(), [=]() {
				m_property_mutex.lock();
				//clear_solver_agent_releated_agents(selected_solver_agent); // Should be removed in the futue
				disable_auto_solving(selected_solver_agent);
				m_property_mutex.unlock();
			});
		}
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_PA_SETTINGS_PROPERTY_NAME)) {
		update_solver_agent_pa_settings(this, property);
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_FILTER_PROPERTY_NAME)) {
		change_combobox_selection(this, property, m_solver_filter_select);
	}
	properties.create(property);

	// a source chosen while the solver was busy is related now - after the cache has the new state
	if (m_solver_source_pending && property->state != INDIGO_BUSY_STATE &&
	    (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_WCS_PROPERTY_NAME) ||
	     client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_PA_STATE_PROPERTY_NAME))) {
		QtConcurrent::run(QThreadPool::globalInstance(), [=]() {
			m_property_mutex.lock();
			apply_solver_source_relation();
			m_property_mutex.unlock();
		});
	}
}

void ImagerWindow::property_delete(indigo_property* property, char *message) {
	Q_UNUSED(message);
	in_main_thread(__FUNCTION__);
	char selected_agent[INDIGO_VALUE_SIZE] = {0};
	char selected_guider_agent[INDIGO_VALUE_SIZE] = {0};
	char selected_mount_agent[INDIGO_VALUE_SIZE] = {0};
	char selected_solver_agent[INDIGO_VALUE_SIZE] = {0};
	char selected_config_agent[INDIGO_VALUE_SIZE] = {0};
	char selected_scripting_agent[INDIGO_VALUE_SIZE] = {0};

	indigo_debug("[REMOVE REMOVE REMOVE REMOVE REMOVE] %s.%s\n", property->device, property->name);
	if (
		(!get_selected_imager_agent(selected_agent) || strncmp(property->device, "Imager Agent", 12)) &&
		(!get_selected_guider_agent(selected_guider_agent) || strncmp(property->device, "Guider Agent", 12)) &&
		(!get_selected_mount_agent(selected_mount_agent) || strncmp(property->device, "Mount Agent", 11)) &&
		(!get_selected_solver_agent(selected_solver_agent) || !is_solver_agent(property->device)) &&
		(!get_selected_scripting_agent(selected_scripting_agent) || strncmp(property->device, "Scripting Agent", 15)) &&
		!get_selected_config_agent(selected_config_agent) &&
		strncmp(property->device, "Configuration agent", 19) &&
		strncmp(property->device, "Configuration Agent", 19)
	) {
		return;
	}
	indigo_debug("[REMOVE REMOVE REMOVE REMOVE] %s.%s\n", property->device, property->name);

	if (
		(!strncmp(property->device, "Configuration agent", 19) || !strncmp(property->device, "Configuration Agent", 19)) &&
		(!strcmp(property->name, AGENT_CONFIG_SETUP_PROPERTY_NAME) || (property->name[0] == '\0'))
	) {
		if (!strncmp(property->device, selected_config_agent, INDIGO_NAME_SIZE)) {
			m_config_dialog->clearConfigs();
		}
		m_config_dialog->removeAgent(property->device);
	}

	// Imager Agent
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_DISK_USAGE_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		update_server_disk_usage(-1, -1, INDIGO_IDLE_STATE);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_POSITION_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("REMOVE %s", property->name);
		set_text(m_focus_position_label, "0");
		set_widget_state(m_focus_position_label, INDIGO_OK_STATE);
		SequenceItemModel::instance().setNumericRange(SC_SET_FOCUSER_POSITION, 0, 0, 100000);
		SequenceItemModel::instance().setNumericIncrement(SC_SET_FOCUSER_POSITION, 0, 1);
		m_fn_ctx.focus_pos = 0;
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_STEPS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("REMOVE %s", property->name);
		set_spinbox_value(m_focus_steps, 0);
		set_enabled(m_focus_steps, false);
	}

	if (client_match_device_property(property, selected_agent, FOCUSER_TEMPERATURE_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("REMOVE %s", property->name);
		set_text(m_focuser_temperature, "");
		m_temperature_compensation_frame->setHidden(true);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_COMPENSATION_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("REMOVE %s", property->name);
		set_spinbox_value(m_focuser_temperature_compensation_steps, 0);
		m_temperature_compensation_frame->setHidden(true);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_MODE_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		set_checkbox_state(m_temperature_compensation_cbox, Qt::Unchecked);
		set_enabled(m_temperature_compensation_cbox, false);
		m_temperature_compensation_frame->setHidden(true);
		//set_enabled(m_focusing_button, false);
		//set_enabled(m_focusing_in_button, false);
		//set_enabled(m_focusing_out_button, false);
	}
	if (client_match_device_property(property, selected_agent, FILTER_CCD_LIST_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		clear_combobox(m_camera_select);

		SequenceItemModel::instance().clearComboOptions(SC_SELECT_IMAGER_CAMERA, 0);
	}
	if (client_match_device_property(property, selected_agent, FILTER_WHEEL_LIST_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		clear_combobox(m_wheel_select);

		SequenceItemModel::instance().clearComboOptions(SC_SELECT_FILTER_WHEEL, 0);
	}
	if (client_match_device_property(property, selected_agent, FILTER_FOCUSER_LIST_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		clear_combobox(m_focuser_select);

		SequenceItemModel::instance().clearComboOptions(SC_SELECT_FOCUSER, 0);
	}
	if (client_match_device_property(property, selected_agent, CCD_MODE_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		clear_combobox(m_frame_size_select);

		SequenceItemModel::instance().clearComboOptions(SC_SELECT_CAMERA_MODE, 0);
	}
	if (client_match_device_property(property, selected_agent, CCD_IMAGE_FORMAT_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		clear_combobox(m_frame_format_select);

		SequenceItemModel::instance().clearComboOptions(SC_SELECT_IMAGE_FORMAT, 0);
	}
	if (client_match_device_property(property, selected_agent, CCD_FRAME_TYPE_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		clear_combobox(m_frame_type_select);
		m_fn_ctx.frame_type.clear();

		SequenceItemModel::instance().clearComboOptions(SC_SELECT_FRAME_TYPE, 0);
	}
	if (client_match_device_property(property, selected_agent, AGENT_ABORT_PROCESS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		set_widget_state(m_abort_exposure_button, INDIGO_OK_STATE);
		set_widget_state(m_focusing_abort_button, INDIGO_OK_STATE);
	}

	if (client_match_device_property(property, selected_agent, AGENT_PROCESS_FEATURES_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		set_checkbox_state(m_imager_dither_cbox, false);
		set_enabled(m_imager_dither_cbox, false);
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_FOCUS_ESTIMATOR_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		select_focuser_data(conf.focuser_display);
		show_widget(m_hfd_stats_frame, true);
		show_widget(m_bahtinov_stats_frame, false);
		show_widget(m_contrast_stats_frame, false);
		clear_combobox(m_focus_estimator_select);
	}
	if (client_match_device_property(property, selected_agent, FOCUSER_REVERSE_MOTION_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		clear_combobox(m_focuser_reverse_select);
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_FOCUS_FAILURE_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		set_checkbox_state(m_focuser_failreturn_cbox, false);
		set_enabled(m_focuser_failreturn_cbox, false);
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_BATCH_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		set_spinbox_value(m_dither_skip, 0);
		set_enabled(m_dither_skip, false);
		char message[100];
		get_flip_string(0, 0, message);
		set_text(m_mount_meridian_flip_label, message);
		m_fn_ctx.exposure_time = 0.0;
	}
	if (client_match_device_property(property, selected_agent, CCD_FRAME_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		set_spinbox_value(m_roi_x, 0);
		set_enabled(m_roi_x, false);
		set_spinbox_value(m_roi_y, 0);
		set_enabled(m_roi_y, false);
		set_spinbox_value(m_roi_w, 0);
		set_enabled(m_roi_w, false);
		set_spinbox_value(m_roi_h, 0);
		set_enabled(m_roi_h, false);
		m_fn_ctx.roi_w = 0;
		m_fn_ctx.roi_h = 0;

		//SequenceItemModel::instance().setNumericRange(SC_SET_FRAME, 0, 0, 50000);  // Left
		SequenceItemModel::instance().setNumericIncrement(SC_SET_FRAME, 0, 1.0);
		SequenceItemModel::instance().setNumericDefaultValue(SC_SET_FRAME, 0, 0.0);

		//SequenceItemModel::instance().setNumericRange(SC_SET_FRAME, 1, 0, 50000); // Top
		SequenceItemModel::instance().setNumericIncrement(SC_SET_FRAME, 1, 1.0);
		SequenceItemModel::instance().setNumericDefaultValue(SC_SET_FRAME, 1, 0.0);

		//SequenceItemModel::instance().setNumericRange(SC_SET_FRAME, 2, 0, 50000);  // Width
		SequenceItemModel::instance().setNumericIncrement(SC_SET_FRAME, 2, 1.0);
		SequenceItemModel::instance().setNumericDefaultValue(SC_SET_FRAME, 2, 50000.0);

		//SequenceItemModel::instance().setNumericRange(SC_SET_FRAME, 3, 0, 50000);  // Height
		SequenceItemModel::instance().setNumericIncrement(SC_SET_FRAME, 3, 1.0);
		SequenceItemModel::instance().setNumericDefaultValue(SC_SET_FRAME, 3, 50000.0);
	}
	if (client_match_device_property(property, selected_agent, AGENT_WHEEL_FILTER_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		clear_combobox(m_filter_select);
		m_fn_ctx.filter_name.clear();

		SequenceItemModel::instance().clearComboOptions(SC_SELECT_FILTER, 0);
	}
	if (client_match_device_property(property, selected_agent, CCD_EXPOSURE_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);

		SequenceItemModel::instance().setNumericRange(SC_CAPTURE_BATCH, 1, 0, 3600.0);
		SequenceItemModel::instance().setNumericIncrement(SC_CAPTURE_BATCH, 1, 1.0);
	}
	if (client_match_device_property(property, selected_agent, CCD_COOLER_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		set_enabled(m_cooler_onoff, false);
		set_checkbox_checked(m_cooler_onoff, false);
		m_fn_ctx.cooler_on = false;
	}
	if (client_match_device_property(property, selected_agent, CCD_COOLER_POWER_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("REMOVE %s", property->name);
		set_text(m_cooler_pwr, "");
		set_widget_state(m_cooler_pwr, INDIGO_OK_STATE);
	}
	if (client_match_device_property(property, selected_agent, CCD_TEMPERATURE_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("REMOVE %s", property->name);
		set_text(m_current_temp, "");
		set_widget_state(m_current_temp, INDIGO_OK_STATE);
		set_enabled(m_set_temp, false);
		m_fn_ctx.set_temp = 0.0;
		m_fn_ctx.cooler_controls_available = false;

		SequenceItemModel::instance().setNumericRange(SC_ENABLE_COOLER, 0, -150.0, 30.0);
		SequenceItemModel::instance().setNumericIncrement(SC_ENABLE_COOLER, 0, 0.5);
	}
	if (client_match_device_property(property, selected_agent, AGENT_START_PROCESS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		m_has_clear_focuser_selection = false;
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_SELECTION_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {

		set_spinbox_value(m_star_x, 0);
		set_enabled(m_star_x, false);

		set_spinbox_value(m_star_y, 0);
		set_enabled(m_star_y, false);

		set_spinbox_value(m_focus_star_radius, 0);
		set_enabled(m_focus_star_radius, false);

		set_spinbox_value(m_focus_star_count, 0);
		set_enabled(m_focus_star_count, false);

		set_enabled(m_focuser_subframe_select, false);
	}
	if (client_match_device_property(property, selected_agent, CCD_GAIN_PROPERTY_NAME) ||
	    client_match_device_property(property, selected_agent, CCD_OFFSET_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {

		set_spinbox_value(m_imager_gain, 0);
		set_enabled(m_imager_gain, false);

		SequenceItemModel::instance().setNumericRange(SC_SET_GAIN, 0, 0, 1000);
		SequenceItemModel::instance().setNumericIncrement(SC_SET_GAIN, 0, 1.0);

		set_spinbox_value(m_imager_offset, 0);
		set_enabled(m_imager_offset, false);
		m_fn_ctx.gain = 0;
		m_fn_ctx.offset = 0;

		SequenceItemModel::instance().setNumericRange(SC_SET_OFFSET, 0, 0, 1000);
		SequenceItemModel::instance().setNumericIncrement(SC_SET_OFFSET, 0, 1.0);
	}
	if (client_match_device_property(property, selected_agent, CCD_BIN_PROPERTY_NAME) ||
		client_match_device_no_property(property, selected_agent)) {

		set_spinbox_value(m_imager_bin_x, 0);
		set_enabled(m_imager_bin_x, false);

		set_spinbox_value(m_imager_bin_y, 0);
		set_enabled(m_imager_bin_y, false);
		m_fn_ctx.bin_x = 1;
		m_fn_ctx.bin_y = 1;
	}

	if (client_match_device_property(property, selected_scripting_agent, "SEQUENCE_STATE") ||
	    client_match_device_property(property, selected_scripting_agent, "SEQUENCE_STEP_STATE") ||
	    client_match_device_no_property(property, selected_scripting_agent)) {
		emit m_sequence_editor2->enable(true);
		emit m_sequence_editor2->setSequenceIdle();
	}

	if (client_match_device_property(property, selected_scripting_agent, AGENT_ABORT_PROCESS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_scripting_agent)) {
		set_widget_state(m_seq_abort_button, INDIGO_OK_STATE);
	}

	// Guider Agent
	if (client_match_device_property(property, selected_guider_agent, CCD_MODE_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		clear_combobox(m_guider_frame_size_select);
	}
	if (client_match_device_property(property, selected_guider_agent, CCD_LENS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		set_spinbox_value(m_guider_focal_lenght, 0);
		set_enabled(m_guider_focal_lenght, false);
	}
	if (client_match_device_property(property, selected_guider_agent, FILTER_CCD_LIST_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		clear_combobox(m_guider_camera_select);

		SequenceItemModel::instance().clearComboOptions(SC_SELECT_GUIDER_CAMERA, 0);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_DITHERING_STRATEGY_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		clear_combobox(m_dither_strategy_select);
	}
	if (client_match_device_property(property, selected_agent, AGENT_IMAGER_FOCUS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);

		set_spinbox_value(m_focus_bl_overshoot, 0);
		set_enabled(m_focus_bl_overshoot, false);

		set_spinbox_value(m_initial_step, 0);
		set_enabled(m_initial_step, false);

		set_spinbox_value(m_final_step, 0);
		set_enabled(m_final_step, false);
		show_widget(m_final_step, true);
		set_text(m_initial_step_label, "Initial step:");
		set_text(m_final_step_label, "Final step:");

		set_spinbox_value(m_ucurve_samples, 0);
		set_enabled(m_ucurve_samples, false);
		show_widget(m_ucurve_samples, false);

		set_spinbox_value(m_ucurve_step, 0);
		set_enabled(m_ucurve_step, false);
		show_widget(m_ucurve_step, false);

		set_spinbox_value(m_focus_backlash, 0);
		set_enabled(m_focus_backlash, false);

		set_spinbox_value(m_focus_stack, 0);
		set_enabled(m_focus_stack, false);

	}
	if (client_match_device_property(property, selected_guider_agent, FILTER_GUIDER_LIST_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		clear_combobox(m_guider_select);

		SequenceItemModel::instance().clearComboOptions(SC_SELECT_GUIDER, 0);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_DETECTION_MODE_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		clear_combobox(m_detection_mode_select);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_DEC_MODE_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		clear_combobox(m_dec_guiding_select);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_CORRECTION_MODE_RA_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		clear_combobox(m_ra_correction_mode_select);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_CORRECTION_MODE_DEC_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		clear_combobox(m_dec_correction_mode_select);
	}

	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_SETTINGS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {
		set_spinbox_value(m_guider_exposure, 0);
		set_enabled(m_guider_exposure, false);

		set_spinbox_value(m_guider_delay, 0);
		set_enabled(m_guider_delay, false);

		set_spinbox_value(m_guide_cal_steps, 0);
		set_enabled(m_guide_cal_steps, false);

		set_spinbox_value(m_guide_cal_drift, 0);
		set_enabled(m_guide_cal_drift, false);

		set_spinbox_value(m_guide_cal_step, 0);
		set_enabled(m_guide_cal_step, false);

		set_spinbox_value(m_guide_dec_backlash, 0);
		set_enabled(m_guide_dec_backlash, false);

		set_checkbox_state(m_guider_apply_backlash_cbox, Qt::Unchecked);
		set_enabled(m_guider_apply_backlash_cbox, false);

		set_spinbox_value(m_guide_rotation, 0);
		set_enabled(m_guide_rotation, false);

		set_spinbox_value(m_guide_ra_speed, 0);
		set_enabled(m_guide_ra_speed, false);

		set_spinbox_value(m_guide_dec_speed, 0);
		set_enabled(m_guide_dec_speed, false);

		set_spinbox_value(m_guide_min_error, 0);
		set_enabled(m_guide_min_error, false);

		set_spinbox_value(m_guide_min_pulse, 0);
		set_enabled(m_guide_min_pulse, false);

		set_spinbox_value(m_guide_max_pulse, 0);
		set_enabled(m_guide_max_pulse, false);

		set_spinbox_value(m_pi_guide_ra_aggr, 0);
		set_enabled(m_pi_guide_ra_aggr, false);
		show_widget(m_pi_guide_ra_aggr, true);


		set_spinbox_value(m_pi_guide_dec_aggr, 0);
		set_enabled(m_pi_guide_dec_aggr, false);
		show_widget(m_pi_guide_dec_aggr, true);

		set_spinbox_value(m_pi_guide_i_gain_ra, 0);
		set_enabled(m_pi_guide_i_gain_ra, false);
		show_widget(m_pi_guide_i_gain_ra, true);

		set_spinbox_value(m_pi_guide_i_gain_dec, 0);
		set_enabled(m_pi_guide_i_gain_dec, false);
		show_widget(m_pi_guide_i_gain_dec, true);

		set_spinbox_value(m_hyst_guide_ra_aggr, 0);
		set_enabled(m_hyst_guide_ra_aggr, false);
		show_widget(m_hyst_guide_ra_aggr, false);

		set_text(m_guide_dec_param1_label, "Aggressiveness (%):");
		set_text(m_guide_dec_param2_label, "Integral gain:");
		show_widget(m_guide_dec_param1_label, true);
		show_widget(m_guide_dec_param2_label, true);

		set_text(m_guide_ra_param1_label, "Aggressiveness (%):");
		set_text(m_guide_ra_param2_label, "Integral gain:");
		show_widget(m_guide_ra_param1_label, true);
		show_widget(m_guide_ra_param2_label, true);

		show_widget(m_pi_i_stack_label, true);
		set_spinbox_value(m_guide_is, 0);
		set_enabled(m_guide_is, false);
		show_widget(m_guide_is, true);

		set_spinbox_value(m_hyst_guide_dec_aggr, 0);
		set_enabled(m_hyst_guide_dec_aggr, false);
		show_widget(m_hyst_guide_dec_aggr, false);

		set_spinbox_value(m_hyst_guide_hysteresis_ra, 0);
		set_enabled(m_hyst_guide_hysteresis_ra, false);
		show_widget(m_hyst_guide_hysteresis_ra, false);

		set_spinbox_value(m_hyst_guide_hysteresis_dec, 0);
		set_enabled(m_hyst_guide_hysteresis_dec, false);
		show_widget(m_hyst_guide_hysteresis_dec, false);

		set_spinbox_value(m_lt_guide_ra_aggr, 0);
		set_enabled(m_lt_guide_ra_aggr, false);
		show_widget(m_lt_guide_ra_aggr, false);

		set_spinbox_value(m_lt_guide_dec_aggr, 0);
		set_enabled(m_lt_guide_dec_aggr, false);
		show_widget(m_lt_guide_dec_aggr, false);

		set_spinbox_value(m_rswitch_guide_dec_aggr, 0);
		set_enabled(m_rswitch_guide_dec_aggr, false);
		show_widget(m_rswitch_guide_dec_aggr, false);

		set_spinbox_value(m_rswitch_fast_threshild, 0);
		set_enabled(m_rswitch_fast_threshild, false);
		show_widget(m_rswitch_fast_threshild, false);

		set_spinbox_value(m_dither_aggr, 0);
		set_enabled(m_dither_aggr, false);

		set_spinbox_value(m_dither_to, 0);
		set_enabled(m_dither_to, false);

		set_spinbox_value(m_guide_is, 0);
		set_enabled(m_guide_is, false);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_FLIP_REVERSES_DEC_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {

		set_checkbox_state(m_guider_reverse_dec_cbox, Qt::Unchecked);
		set_enabled(m_guider_reverse_dec_cbox, false);
	}
	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_SELECTION_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {

		set_spinbox_value(m_guide_star_x, 0);
		set_enabled(m_guide_star_x, false);

		set_spinbox_value(m_guide_star_y, 0);
		set_enabled(m_guide_star_y, false);

		set_spinbox_value(m_guide_star_radius, 0);
		set_enabled(m_guide_star_radius, false);

		set_spinbox_value(m_guide_star_count, 0);
		set_enabled(m_guide_star_count, false);

		set_spinbox_value(m_guide_edge_clipping, 0);
		set_enabled(m_guide_edge_clipping, false);

		set_enabled(m_guider_subframe_select, false);

		show_guider_selection(false);
		show_guider_extra_selection(false);
		show_guider_reference(false);
		show_guider_edge_clipping(false);
		move_resize_guider_selection(0, 0, 1);
		move_guider_reference(0, 0);
		resize_guider_edge_clipping(0);
		set_guider_label(INDIGO_IDLE_STATE, " Stopped ");
	}
	if (client_match_device_property(property, selected_guider_agent, CCD_JPEG_SETTINGS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {
		// nothing to do here yet
	}

	if (client_match_device_property(property, selected_guider_agent, AGENT_START_PROCESS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {
		m_has_clear_guider_selection = false;
	}

	if (client_match_device_property(property, selected_guider_agent, CCD_GAIN_PROPERTY_NAME) ||
	    client_match_device_property(property, selected_guider_agent, CCD_OFFSET_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {

		set_spinbox_value(m_guider_gain, 0);
		set_enabled(m_guider_gain, false);

		set_spinbox_value(m_guider_offset, 0);
		set_enabled(m_guider_offset, false);
	}

	if (client_match_device_property(property, selected_guider_agent, AGENT_ABORT_PROCESS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {
		set_widget_state(m_guider_stop_button, INDIGO_OK_STATE);
	}

	if (client_match_device_property(property, selected_guider_agent, AGENT_GUIDER_STATS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_guider_agent)) {
		configure_corr_response(m_guider_corr_response_ra_label, m_guider_corr_response_ra_bar, false, "", "");
		configure_corr_response(m_guider_corr_response_dec_label, m_guider_corr_response_dec_bar, false, "", "");
		update_gp_model_state(this, nullptr, m_ra_correction_mode == GUIDER_CORRECTION_MKGP);
	}

	// Mount Agent
	if (client_match_device_property(property, selected_mount_agent, AGENT_ABORT_PROCESS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		set_widget_state(m_mount_abort_button, INDIGO_OK_STATE);
	}
	if (client_match_device_property(property, selected_mount_agent, FILTER_MOUNT_LIST_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		clear_combobox(m_mount_select);

		SequenceItemModel::instance().clearComboOptions(SC_SELECT_MOUNT, 0);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_EQUATORIAL_COORDINATES_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		set_lcd(m_mount_ra_label, "0: 00:00.0", INDIGO_IDLE_STATE);
		set_lcd(m_mount_dec_label, "0' 00 00.0", INDIGO_IDLE_STATE);
		m_mount_ra = 0;
		m_mount_dec = 0;
		set_text(m_mount_ra_input, "");
		set_text(m_mount_dec_input, "");
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_HORIZONTAL_COORDINATES_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		QString zero_str(indigo_dtos(0, "%d° %02d' %04.1f\""));
		set_text(m_mount_az_label, zero_str);
		set_widget_state(m_mount_az_label, INDIGO_IDLE_STATE);
		set_text(m_mount_alt_label, zero_str);
		set_widget_state(m_mount_alt_label, INDIGO_IDLE_STATE);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_HORIZONTAL_COORDINATES_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		QString zero_str(indigo_dtos(0, "%d:%02d:%02d"));
		set_text(m_mount_lst_label, zero_str);
		set_widget_state(m_mount_lst_label, INDIGO_IDLE_STATE);
		set_text(m_mount_ttr_label, zero_str);
		m_mount_ttr_label->setToolTip("");
		set_widget_state(m_mount_ttr_label, INDIGO_IDLE_STATE);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_PARK_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		set_checkbox_state(m_mount_park_cbox, Qt::Unchecked);
		set_text(m_mount_park_cbox, "Park");
		set_enabled(m_mount_park_cbox, false);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_HOME_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		set_checkbox_state(m_mount_home_cbox, Qt::Unchecked);
		set_text(m_mount_home_cbox, "Go home");
		set_enabled(m_mount_home_cbox, false);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_TRACKING_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		set_checkbox_state(m_mount_track_cbox, Qt::Unchecked);
		set_text(m_mount_track_cbox, "Tracking");
		set_enabled(m_mount_track_cbox, false);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_SLEW_RATE_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		set_enabled(m_mount_guide_rate_cbox, false);
		set_enabled(m_mount_center_rate_cbox, false);
		set_enabled(m_mount_find_rate_cbox, false);
		set_enabled(m_mount_max_rate_cbox, false);
		set_checkbox_state(m_mount_guide_rate_cbox, Qt::Unchecked);
		set_checkbox_state(m_mount_center_rate_cbox, Qt::Unchecked);
		set_checkbox_state(m_mount_find_rate_cbox, Qt::Unchecked);
		set_checkbox_state(m_mount_max_rate_cbox, Qt::Unchecked);
	}
	if (client_match_device_property(property, selected_mount_agent, MOUNT_SIDE_OF_PIER_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		set_text(m_mount_side_of_pier_label, "Side of pier: Unknown");
		set_widget_state(m_mount_side_of_pier_label, INDIGO_IDLE_STATE);
		set_dome_side_of_pier(DomeView::SideOfPierAuto);
	}
	if (client_match_device_property(property, selected_mount_agent, FILTER_GPS_LIST_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		clear_combobox(m_mount_gps_select);

		SequenceItemModel::instance().clearComboOptions(SC_SELECT_GPS, 0);
	}
	if (client_match_device_property(property, selected_mount_agent, FILTER_JOYSTICK_LIST_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		clear_combobox(m_mount_joystick_select);
	}
	QString geographic_coords_property = QString("GPS_") + QString(GEOGRAPHIC_COORDINATES_PROPERTY_NAME);
	if (client_match_device_property(property, selected_mount_agent, geographic_coords_property.toUtf8().constData()) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		QString zero_str(indigo_dtos(0, "%d:%02d:%04.1f"));
		set_text(m_gps_latitude, zero_str);
		set_widget_state(m_gps_latitude, INDIGO_IDLE_STATE);
		set_text(m_gps_longitude, zero_str);
		set_widget_state(m_gps_longitude, INDIGO_IDLE_STATE);
		set_text(m_gps_elevation, "0");
		set_widget_state(m_gps_elevation, INDIGO_IDLE_STATE);
	}
	QString utc_time_property = QString("GPS_") + QString(UTC_TIME_PROPERTY_NAME);
	if (client_match_device_property(property, selected_mount_agent, utc_time_property.toUtf8().constData()) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		set_text(m_gps_utc, "");
		set_widget_state(m_gps_utc, INDIGO_IDLE_STATE);
	}
	if (client_match_device_property(property, selected_mount_agent, GPS_STATUS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		set_text(m_gps_status, "Unknown");
		set_widget_state(m_gps_status, INDIGO_IDLE_STATE);
	}
	if (client_match_device_property(property, selected_mount_agent,  GEOGRAPHIC_COORDINATES_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		QString zero_str(indigo_dtos(0, "%d:%02d:%04.1f"));
		set_text(m_mount_latitude, zero_str);
		set_widget_state(m_mount_latitude, INDIGO_IDLE_STATE);
		set_text(m_mount_longitude, zero_str);
		set_widget_state(m_mount_longitude, INDIGO_IDLE_STATE);
		set_lineedit_text(m_mount_lon_input, "");
		set_enabled(m_mount_lon_input, false);
		set_lineedit_text(m_mount_lat_input, "");
		set_enabled(m_mount_lat_input, false);
	}
	utc_time_property = QString("MOUNT_") + QString(UTC_TIME_PROPERTY_NAME);
	if (client_match_device_property(property, selected_mount_agent, utc_time_property.toUtf8().constData()) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		set_text(m_mount_utc, "");
		set_widget_state(m_mount_utc, INDIGO_IDLE_STATE);
	}
	if (client_match_device_property(property, selected_mount_agent, AGENT_SET_HOST_TIME_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		set_checkbox_state(m_mount_sync_time_cbox, Qt::Unchecked);
		set_enabled(m_mount_sync_time_cbox, false);
	}
	if (client_match_device_property(property, selected_mount_agent, FILTER_ROTATOR_LIST_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		clear_combobox(m_rotator_select);

		SequenceItemModel::instance().clearComboOptions(SC_SELECT_ROTATOR, 0);
	}
	if (client_match_device_property(property, selected_mount_agent, FILTER_DOME_LIST_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s\n", property->device);
		clear_combobox(m_dome_select);

		SequenceItemModel::instance().clearComboOptions(SC_SELECT_DOME, 0);
	}
	/* No dome any more - zero the radius, which the view draws as no dome. */
	if (client_match_device_property(property, selected_mount_agent, DOME_DIMENSION_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("REMOVE %s", property->name);
		m_have_dome = false;
		m_wide_slit = false;
		update_dome_view_type(this);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_HORIZONTAL_COORDINATES_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("REMOVE %s", property->name);
		m_have_azimuth = false;
		update_dome_view_type(this);
		set_text(m_dome_az_label, "0.00°");
		set_widget_state(m_dome_az_label, INDIGO_OK_STATE);
		set_spinbox_value(m_dome_az, 0);
		set_enabled(m_dome_az, false);
		set_widget_state(m_dome_az, INDIGO_OK_STATE);
		set_widget_state(m_dome_az_goto_button, INDIGO_OK_STATE);
		set_button_icon(m_dome_az_goto_button, ":resource/play.png");
		SequenceItemModel::instance().setNumericRange(SC_DOME_SLEW, 0, 0, 360);
		SequenceItemModel::instance().setNumericIncrement(SC_DOME_SLEW, 0, 1);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_SHUTTER_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("REMOVE %s", property->name);
		set_dome_shutter(0, false);
		set_text(m_dome_shutter_cbox, "Shutter closed");
		set_checkbox_state(m_dome_shutter_cbox, Qt::Unchecked);
		set_widget_state(m_dome_shutter_cbox, INDIGO_OK_STATE);
		set_enabled(m_dome_shutter_cbox, false);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_STEPS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("REMOVE %s", property->name);
		set_spinbox_value(m_dome_relative, 0);
		set_widget_state(m_dome_relative, INDIGO_OK_STATE);
		set_enabled(m_dome_relative, false);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_PARK_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("REMOVE %s", property->name);
		set_text(m_dome_park_cbox, "Unparked");
		set_checkbox_state(m_dome_park_cbox, Qt::Unchecked);
		set_widget_state(m_dome_park_cbox, INDIGO_OK_STATE);
		set_enabled(m_dome_park_cbox, false);
	}
	if (client_match_device_property(property, selected_mount_agent, DOME_SLAVING_PROPERTY_NAME) ||
	    client_match_device_property(property, selected_mount_agent, AGENT_PROCESS_FEATURES_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("REMOVE %s", property->name);
		set_checkbox_checked(m_dome_slaving_cbox, false);
		set_enabled(m_dome_slaving_cbox, false);
		set_text(m_dome_slaving_status_label, "<img src=\":resource/led-grey.png\"> Not slaved");
	}
	if (client_match_device_property(property, selected_mount_agent, ROTATOR_POSITION_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("REMOVE %s", property->name);
		set_text(m_rotator_position_label, "0.000°");
		set_widget_state(m_rotator_position_label, INDIGO_OK_STATE);
		set_rotator_position(0, false);
		set_rotator_limits(0, 360);
		set_rotator_target_visible(false);
		set_rotator_pick_enabled(false);
		set_button_icon(m_rotator_position_button, ":resource/play.png");
		SequenceItemModel::instance().setNumericRange(SC_SET_ROTATOR_ANGLE, 0, -180, 360);
		SequenceItemModel::instance().setNumericIncrement(SC_SET_ROTATOR_ANGLE, 0, 10);
	}
	if (client_match_device_property(property, selected_mount_agent, ROTATOR_RELATIVE_MOVE_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("REMOVE %s", property->name);
		set_spinbox_value(m_rotator_relative, 0);
		set_enabled(m_rotator_relative, false);
	}
	if (client_match_device_property(property, selected_mount_agent, ROTATOR_DIRECTION_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		set_checkbox_state(m_rotator_reverse_cbox, false);
		set_enabled(m_rotator_reverse_cbox, false);
	}
	if (client_match_device_property(property, selected_mount_agent, AGENT_FIELD_DEROTATION_PROPERTY_NAME) ||
	    client_match_device_property(property, selected_mount_agent, AGENT_PROCESS_FEATURES_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		set_checkbox_state(m_rotator_derotate_cbox, false);
		set_enabled(m_rotator_derotate_cbox, false);
		set_text(m_derotation_status_label, "<img src=\":resource/led-grey.png\"> Idle");
	}
	// the status light going away only invalidates the label, not the checkbox
	if (client_match_device_property(property, selected_mount_agent, AGENT_MOUNT_STATE_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_mount_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		set_text(m_derotation_status_label, "<img src=\":resource/led-grey.png\"> Idle");
	}


	// Solver Agent
	if (client_match_device_property(property, selected_solver_agent, FILTER_RELATED_AGENT_LIST_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_solver_agent)) {
		indigo_debug("[REMOVE REMOVE] %s.%s\n", property->device, property->name);
		clear_combobox(m_solver_source_select1);
		clear_combobox(m_solver_source_select2);
		clear_combobox(m_solver_source_select3);
		set_enabled(m_solver_exposure1, false);
		set_enabled(m_solver_exposure2, false);
		//set_enabled(m_solver_exposure3, false);
		//set_enabled(m_mount_use_solver_cbox, false);
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_FILTER_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_solver_agent)) {
		clear_combobox(m_solver_filter_select);
		set_enabled(m_solver_filter_select, false);
		SequenceItemModel::instance().clearComboOptions(SC_SET_SOLVER_FILTER, 0);
	}
	if (client_match_device_no_property(property, selected_solver_agent)) {
		m_solver_source_pending = false;
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_WCS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_solver_agent)) {
		set_text(m_solver_ra_solution, "");
		set_widget_state(m_solver_ra_solution, INDIGO_IDLE_STATE);
		set_text(m_solver_dec_solution, "");
		set_widget_state(m_solver_dec_solution, INDIGO_IDLE_STATE);
		set_text(m_solver_angle_solution, "");
		set_widget_state(m_solver_angle_solution, INDIGO_IDLE_STATE);
		set_text(m_solver_fsize_solution, "");
		set_widget_state(m_solver_fsize_solution, INDIGO_IDLE_STATE);
		set_text(m_solver_scale_solution, "");
		set_widget_state(m_solver_scale_solution, INDIGO_IDLE_STATE);
		set_text(m_solver_parity_solution, "");
		set_widget_state(m_solver_parity_solution, INDIGO_IDLE_STATE);
		set_text(m_solver_usedindex_solution, "");
		set_widget_state(m_solver_usedindex_solution, INDIGO_IDLE_STATE);
		set_text(m_solver_status_label1, "<img src=\":resource/led-grey.png\"> Idle");
		set_text(m_solver_status_label2, "<img src=\":resource/led-grey.png\"> Idle");
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_HINTS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_solver_agent)) {
		set_lineedit_text(m_solver_ra_hint, "");
		set_widget_state(m_solver_ra_hint, INDIGO_IDLE_STATE);
		set_enabled(m_solver_ra_hint, false);

		set_lineedit_text(m_solver_dec_hint, "");
		set_widget_state(m_solver_dec_hint, INDIGO_IDLE_STATE);
		set_enabled(m_solver_dec_hint, false);

		set_spinbox_value(m_solver_radius_hint, 0);
		set_enabled(m_solver_radius_hint, false);

		set_spinbox_value(m_solver_scale_hint, 0);
		set_enabled(m_solver_scale_hint, false);

		set_spinbox_value(m_solver_ds_hint, 0);
		set_enabled(m_solver_ds_hint, false);

		set_spinbox_value(m_solver_parity_hint, 0);
		set_enabled(m_solver_parity_hint, false);

		set_spinbox_value(m_solver_depth_hint, 0);
		set_enabled(m_solver_depth_hint, false);

		set_spinbox_value(m_solver_tlimit_hint, 0);
		set_enabled(m_solver_tlimit_hint, false);
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_PA_STATE_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_solver_agent)) {
		set_text(m_pa_error_az_label, "");
		set_text(m_pa_error_alt_label, "");
		set_text(m_pa_error_label, "");
		set_text(m_pa_status_label, "<img src=\":resource/led-grey.png\"> Idle");
	}
	if (client_match_device_property(property, selected_solver_agent, AGENT_PLATESOLVER_PA_SETTINGS_PROPERTY_NAME) ||
	    client_match_device_no_property(property, selected_solver_agent)) {
		set_enabled(m_solver_exposure3, false);
		set_enabled(m_pa_move_ha, false);
		set_enabled(m_mount_start_pa_button, false);
		set_enabled(m_mount_recalculate_pe_button, false);
		set_enabled(m_mount_pa_stop_button, false);
		set_enabled(m_pa_refraction_cbox, false);
		set_spinbox_value(m_pa_move_ha, 0);
		set_checkbox_checked(m_pa_refraction_cbox, 0);
	}
}

void ImagerWindow::on_property_delete(indigo_property* property, char *message) {
	if (m_scheduler->wantsProperty(property->device, property->name)) {
		scheduler_property_delete(property);
	}

	if (
		(strncmp(property->device, "Imager Agent", 12)) &&
		(strncmp(property->device, "Guider Agent", 12)) &&
		(strncmp(property->device, "Mount Agent", 11)) &&
		(!is_solver_agent(property->device)) &&
		(strncmp(property->device, "Configuration agent", 19)) &&
		(strncmp(property->device, "Configuration Agent", 19)) &&
		(strncmp(property->device, "Scripting Agent", 15)) &&
		(strncmp(property->device, "Server", 6))
	) {
		properties.remove(property);
		free(property);
		return;
	}

	property_delete(property, message);

	if (!strncmp(property->device, "Server", 6) && property->name[0] == '\0') {
		solver_server_removed(QString(property->device));
	}

	if (client_match_device_property(property, property->device, INFO_PROPERTY_NAME) ||
		client_match_device_no_property(property, property->device)) {
		QString name = QString(property->device);

		on_tab_changed(m_tools_tabbar->currentIndex());
		int selected_index = m_agent_imager_select->currentIndex();
		int index = m_agent_imager_select->findText(name);
		if (index >= 0) {
			remove_combobox_item(m_agent_imager_select, index);
			if (selected_index == index) {
				set_combobox_current_index(m_agent_imager_select, 0);
				on_agent_selected(0);
			}
			indigo_debug("[REMOVE imager agent] %s\n", name.toUtf8().data());
		} else {
			indigo_debug("[NOT FOUND imager agent] %s\n", name.toUtf8().data());
		}

		selected_index = m_agent_guider_select->currentIndex();
		index = m_agent_guider_select->findText(name);
		if (index >= 0) {
			remove_combobox_item(m_agent_guider_select, index);
			if (selected_index == index) {
				set_combobox_current_index(m_agent_guider_select, 0);
				on_guider_agent_selected(0);
			}
			indigo_debug("[REMOVE guider agent] %s\n", name.toUtf8().data());
		} else {
			indigo_debug("[NOT FOUND guider agent] %s\n", name.toUtf8().data());
		}

		selected_index = m_agent_mount_select->currentIndex();
		index = m_agent_mount_select->findText(name);
		if (index >= 0) {
			remove_combobox_item(m_agent_mount_select, index);
			if (selected_index == index) {
				set_combobox_current_index(m_agent_mount_select, 0);
				on_mount_agent_selected(0);
			}
			indigo_debug("[REMOVE mount agent] %s\n", name.toUtf8().data());
		} else {
			indigo_debug("[NOT FOUND mount agent] %s\n", name.toUtf8().data());
		}

		selected_index = m_agent_solver_select->currentIndex();
		index = m_agent_solver_select->findText(name);
		if (index >= 0) {
			remove_combobox_item(m_agent_solver_select, index);
			if (selected_index == index) {
				set_combobox_current_index(m_agent_solver_select, 0);
				on_solver_agent_selected(0);
			}
			indigo_debug("[REMOVE solver agent] %s\n", name.toUtf8().data());
		} else {
			indigo_debug("[NOT FOUND solver agent] %s\n", name.toUtf8().data());
		}

		selected_index = m_agent_scripting_select->currentIndex();
		index = m_agent_scripting_select->findText(name);
		if (index >= 0) {
			remove_combobox_item(m_agent_scripting_select, index);
			if (selected_index == index) {
				set_combobox_current_index(m_agent_scripting_select, 0);
				on_scripting_agent_selected(0);
			}
			indigo_debug("[REMOVE scripting agent] %s\n", name.toUtf8().data());
		} else {
			indigo_debug("[NOT FOUND scripting agent] %s\n", name.toUtf8().data());
		}

	}
	properties.remove(property);
	free(property);
}
