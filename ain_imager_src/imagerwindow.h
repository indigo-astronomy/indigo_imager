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


#ifndef IMAGERWINDOW_H
#define IMAGERWINDOW_H

// Maximum number of guider samples kept and plotted
#define GUIDER_MAX_DATA_POINTS 120
#define GUIDER_GRAPH_BOTH_POINTS 54

#include <stdio.h>
#include <QApplication>
#include <QMainWindow>
#include <QComboBox>
#include <indigo/indigo_bus.h>
#include <indigo/indigo_names.h>
#include <imageviewer.h>
#include <live_stacker.h>
#include <widget_state.h>
#include <conf.h>
#include <PolarAlignmentWidget/PolarAlignmentWidget.h>
#include <DomeView/DomeView.h>
#include <RotatorView/RotatorView.h>
#include <SkyMapView/SkyMapView.h>

class QServiceModel;
class QIndigoServers;
class BalanceBar;

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QSplitter>
#include <QTreeView>
#include <QMenuBar>
#include <QProgressBar>
#include <QIcon>
#include <QLabel>
#include <QPixmap>
#include <QTextEdit>
#include <QPushButton>
#include <QToolButton>
#include <QScrollArea>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLCDNumber>
#include <QMessageBox>
#include <QActionGroup>
#include <QHash>
#include <QSet>
#include <QTimer>
#include <QLineEdit>
#include <QCheckBox>
#include <QStandardPaths>
#include <QDir>
#include <QDateTime>
#include <QFileDialog>
#include <QSoundEffect>
#include <QTableView>
#include <QListWidget>
#include <QStackedWidget>
#include <QThread>
#include <QtConcurrentRun>
#include <QProcess>
#include <QMovie>
#include "focusgraph.h"
#include "syncutils.h"
#include "customobjectmodel.h"
#include "qaddcustomobject.h"
#include "qconfigdialog.h"
#include <IndigoSequence.h>

class ImagerWindow : public QMainWindow {
	Q_OBJECT
public:
	explicit ImagerWindow(QWidget *parent = nullptr);
	virtual ~ImagerWindow();
	void property_define_delete(indigo_property* property, char *message, bool action_deleted);

	bool get_selected_imager_agent(char * selected_agent) const {
		if (!selected_agent || !m_agent_imager_select) return false;
		strncpy(selected_agent, m_agent_imager_select->currentData().toString().toUtf8().constData(), INDIGO_NAME_SIZE);
		indigo_debug("SELECTED IMAGER AGENT = %s", selected_agent);
		return true;
	};

	bool get_selected_guider_agent(char * selected_agent) const {
		if (!selected_agent || !m_agent_guider_select) return false;
		strncpy(selected_agent, m_agent_guider_select->currentData().toString().toUtf8().constData(), INDIGO_NAME_SIZE);
		indigo_debug("SELECTED GUIDER AGENT = %s", selected_agent);
		return true;
	};

	bool get_selected_mount_agent(char * selected_agent) const {
		if (!selected_agent || !m_agent_mount_select) return false;
		strncpy(selected_agent, m_agent_mount_select->currentData().toString().toUtf8().constData(), INDIGO_NAME_SIZE);
		indigo_debug("SELECTED GUIDER AGENT = %s", selected_agent);
		return true;
	};

	bool get_selected_config_agent(char * selected_agent) const {
		if (!m_config_dialog) return false;
		strncpy(selected_agent, m_config_dialog->getSelectedAgent().toUtf8().constData(), INDIGO_NAME_SIZE);
		return true;
	}

	bool get_selected_solver_agent(char * selected_agent) const {
		if (!selected_agent || !m_agent_solver_select) return false;
		strncpy(selected_agent, m_agent_solver_select->currentData().toString().toUtf8().constData(), INDIGO_NAME_SIZE);
		indigo_debug("SELECTED SOLVER AGENT = %s", selected_agent);
		return true;
	};

	bool get_selected_scripting_agent(char * selected_agent) const {
		if (!selected_agent || !m_agent_scripting_select) return false;
		strncpy(selected_agent, m_agent_scripting_select->currentData().toString().toUtf8().constData(), INDIGO_NAME_SIZE);
		indigo_debug("SELECTED SCRIPTING AGENT = %s", selected_agent);
		return true;
	};

	void play_sound(int alarm);

private:
	QSoundEffect *m_sound_ok;
	QSoundEffect *m_sound_warning;
	QSoundEffect *m_sound_alert;

	void property_delete(indigo_property* property, char *message);
	void property_define(indigo_property* property, char *message);

	friend void update_ccd_image_file(ImagerWindow *w, indigo_property *property);
	friend void update_focus_failreturn(ImagerWindow *w, indigo_property *property);
	friend void update_cooler_onoff(ImagerWindow *w, indigo_property *property);
	friend void update_cooler_power(ImagerWindow *w, indigo_property *property);
	friend void update_agent_process_features(ImagerWindow *w, indigo_property *property);
	friend void update_agent_imager_meridian_flip_label(ImagerWindow *w, indigo_property *property);
	friend void update_focuser_temperature(ImagerWindow *w, indigo_property *property);
	friend void update_focuser_temperature_compensation_steps(ImagerWindow *w, indigo_property *property);
	friend void update_focuser_mode(ImagerWindow *w, indigo_property *property);
	friend void update_focuser_poition(ImagerWindow *w, indigo_property *property, bool uppdate_input);
	friend void update_rotator_poition(ImagerWindow *w, indigo_property *property, bool uppdate_input);
	friend void update_rotator_reverse(ImagerWindow *w, indigo_property *property);
	friend void update_rotator_derotation(ImagerWindow *w, indigo_property *property);
	friend void update_rotator_derotation_status(ImagerWindow *w, indigo_property *property);
	friend void update_dome_dimensions(ImagerWindow *w, indigo_property *property);
	friend void update_dome_view_type(ImagerWindow *w);
	friend void update_dome_park(ImagerWindow *w, indigo_property *property);
	friend void update_dome_steps(ImagerWindow *w, indigo_property *property);
	friend void update_dome_slaving(ImagerWindow *w, indigo_property *property);
	friend void update_dome_slaving_status(ImagerWindow *w, indigo_property *property);
	friend void update_dome_azimuth(ImagerWindow *w, indigo_property *property, bool update_input);
	friend void update_dome_shutter(ImagerWindow *w, indigo_property *property);
	friend void update_dome_view_telescope(ImagerWindow *w, indigo_property *property);
	friend void update_dome_view_latitude(ImagerWindow *w, indigo_property *property);
	friend void update_dome_view_optics(ImagerWindow *w, indigo_property *property);
	friend void update_imager_selection_property(ImagerWindow *w, indigo_property *property);
	friend void update_guider_selection_property(ImagerWindow *w, indigo_property *property);
	friend void update_agent_imager_gain_offset_property(ImagerWindow *w, indigo_property *property);
	friend void update_agent_imager_binning_property(ImagerWindow *w, indigo_property *property);
	friend void update_agent_guider_gain_offset_property(ImagerWindow *w, indigo_property *property);
	friend void update_agent_guider_focal_length_property(ImagerWindow *w, indigo_property *property);
	friend void update_focus_setup_property(ImagerWindow *w, indigo_property *property);
	friend void update_focus_estimator_property(ImagerWindow *w, indigo_property *property);
	friend void update_agent_imager_batch_dithering(ImagerWindow *w, indigo_property *property);
	friend void update_agent_imager_batch_property(ImagerWindow *w, indigo_property *property);
	friend void update_ccd_frame_property(ImagerWindow *w, indigo_property *property, bool is_define);
	friend void update_wheel_slot_property(ImagerWindow *w, indigo_property *property);
	friend void update_agent_imager_stats_property(ImagerWindow *w, indigo_property *property);
	friend void update_ccd_local_mode(ImagerWindow *w, indigo_property *property);
	friend void update_ccd_exposure(ImagerWindow *w, indigo_property *property);
	friend void update_scripting_sequence_state(ImagerWindow *w, indigo_property *property);
	friend void handle_scripting_on_load_script(ImagerWindow *w, indigo_property *property);
	friend void update_guider_stats(ImagerWindow *w, indigo_property *property);
	friend void update_guider_settings(ImagerWindow *w, indigo_property *property);
	friend void update_guider_apply_dec_backlash(ImagerWindow *w, indigo_property *property);
	friend void update_guider_reverse_dec(ImagerWindow *w, indigo_property *property);
	friend void update_guider_correction_property(ImagerWindow *w, indigo_property *property);
	friend void update_gp_model_state(ImagerWindow *w, indigo_property *stats, bool mkgp);
	friend void agent_guider_start_process_change(ImagerWindow *w, indigo_property *property);
	friend void update_mount_ra_dec(ImagerWindow *w, indigo_property *property, bool update_input);
	friend void update_mount_az_alt(ImagerWindow *w, indigo_property *property);
	friend void update_mount_lst(ImagerWindow *w, indigo_property *property);
	friend void update_mount_display_coordinates(ImagerWindow *w, indigo_property *property);
	friend void update_mount_park(ImagerWindow *w, indigo_property *property);
	friend void update_mount_home(ImagerWindow *w, indigo_property *property);
	friend void update_mount_track(ImagerWindow *w, indigo_property *property);
	friend void update_mount_slew_rates(ImagerWindow *w, indigo_property *property);
	friend void update_mount_side_of_pier(ImagerWindow *w, indigo_property *property);
	friend void update_mount_gps_lon_lat_elev(ImagerWindow *w, indigo_property *property);
	friend void update_mount_gps_utc(ImagerWindow *w, indigo_property *property);
	friend void update_mount_gps_status(ImagerWindow *w, indigo_property *property);
	friend void update_mount_lon_lat(ImagerWindow *w, indigo_property *property);
	friend void update_mount_utc(ImagerWindow *w, indigo_property *property);
	friend void update_mount_agent_sync_time(ImagerWindow *w, indigo_property *property);
	friend void configure_guider_overlays(ImagerWindow *w, char *device, indigo_property *property);
	friend void log_guide_header(ImagerWindow *w, char *device_name);
	friend void update_solver_agent_wcs(ImagerWindow *w, indigo_property *property);
	friend void update_solver_agent_hints(ImagerWindow *w, indigo_property *property);
	friend void define_ccd_exposure_property(ImagerWindow *w, indigo_property *property);
	friend int update_solver_agent_pa_error(ImagerWindow *w, indigo_property *property);
	friend void update_solver_agent_pa_settings(ImagerWindow *w, indigo_property *property);
	friend void change_server_disk_usage(ImagerWindow *w, indigo_property *property);

	public:
	void updatePolarAlignmentOverlay(double azError, double altError);
	void showPolarAlignmentOverlayMarker(bool show);
	void setPolarAlignmentOverlayWarning(bool show);

signals:
	void enable_blobs(bool on);
	void rebuild_blob_previews();

	void update_server_disk_usage(double total_mb, double free_mb, int state);

	void set_enabled(QWidget *widget, bool enabled);
	void set_widget_state(QWidget *widget, int state);
	void set_guider_label(int state, const char *text);
	void set_spinbox_value(QSpinBox *widget, double value);
	void set_spinbox_value(QDoubleSpinBox *widget, double value);
	void configure_spinbox(QSpinBox *widget, indigo_item *item, int perm);
	void configure_spinbox(QDoubleSpinBox *widget, indigo_item *item, int perm);
	void set_checkbox_checked(QCheckBox *widget, bool checked);
	void set_checkbox_state(QCheckBox *widget, int state);
	void set_text(QLabel *widget, QString text);
	void set_text(QLineEdit *widget, QString text);
	void set_text(QPushButton *widget, QString text);
	void set_text(QCheckBox *widget, QString text);
	void show_widget(QWidget *widget, bool show);
	void set_tooltip(QWidget *widget, QString tooltip);
	void set_special_value_text(QAbstractSpinBox *widget, QString text);
	void set_button_icon(QToolButton *widget, QString resource);
	void configure_corr_response(QLabel *label, QWidget *bar, bool reported, QString text, QString tooltip);

	void set_lcd(QLCDNumber *widget, QString text, int state);

	/* RotatorView updates - emitted from the INDIGO thread, applied in the
	   GUI thread by the matching slots below. */
	void set_rotator_position(double angle, bool busy);
	void set_rotator_target(double angle);
	void set_rotator_target_visible(bool visible);
	void set_rotator_pick_enabled(bool enabled);
	void set_rotator_limits(double minimum, double maximum);
	void set_rotator_reversed(bool reversed);

	/* DomeView updates - emitted from the INDIGO thread, applied in the GUI
	   thread by the matching slots below. */
	void set_dome_type(int type);
	void set_dome_dimensions(double radius, double shutter_width, double offset_ns, double offset_ew, double offset_vertical, double ota_offset);
	void set_dome_azimuth(double azimuth, bool busy);
	void set_dome_shutter(double position, bool busy);
	void set_dome_telescope(double azimuth, double altitude);
	void set_dome_side_of_pier(int side);
	void set_dome_latitude(double latitude);
	void set_dome_optics(double aperture, double tube_length);

	/* SkyMapView updates - emitted by the property handlers, applied in the
	   GUI thread by the matching slots below. */
	void set_sky_map_telescope(double ra, double dec, double target_ra, double target_dec, bool slewing);
	void clear_sky_map_telescope();
	void set_sky_map_location(double latitude, double longitude);
	void clear_sky_map_location();
	/* the camera field of view in degrees from CCD_LENS_FOV of the imager
	   agent, and from the last plate solve with its angle - zero clears */
	void set_sky_map_lens_frame(double width, double height);
	void set_sky_map_solved_frame(double width, double height, double angle);

	void set_combobox_current_text(QComboBox *combobox, const QString &item);
	void set_combobox_current_index(QComboBox *combobox, int index);
	void set_lineedit_text(QLineEdit *line_edit, const QString &text);
	void clear_combobox(QComboBox *combobox);
	void add_combobox_item(QComboBox *combobox, const QString &item, const QString& data);
	void remove_combobox_item(QComboBox *combobox, int index);

	void show_focuser_selection(bool show);
	void show_focuser_extra_selection(bool show);
	void move_resize_focuser_selection(double x, double y, int size);
	void move_resize_focuser_extra_selection(QList<QPointF> &point_list, int size);

	void show_guider_selection(bool show);
	void move_resize_guider_selection(double x, double y, int size);
	void move_resize_guider_extra_selection(QList<QPointF> &point_list, int size);
	void show_guider_extra_selection(bool show);
	void show_guider_reference(bool show);
	void move_guider_reference(double x, double y);
	void show_guider_edge_clipping(bool show);
	void resize_guider_edge_clipping(double edge_clipping);

public slots:
	void on_update_server_disk_usage(double total_mb, double free_mb, int state);
	void on_exposure_start_stop(bool clicked);
	void on_sequence_start_stop(bool clicked);
	void on_sequence_pause(bool clicked);
	void on_preview_start_stop(bool clicked);
	void on_abort(bool clicked);
	void on_pause(bool clicked);
	void on_reset(bool clicked);
	void on_live_stack_reset();
	void on_live_stack_changed(bool status);
	void on_stack_updated();
	void reset_live_stack();
	void on_window_log(indigo_property* property, const char *message);
	void on_property_define(indigo_property* property, char *message);
	void on_property_change(indigo_property* property, char *message);
	void on_property_delete(indigo_property* property, char *message);
	void on_message_sent(indigo_property* property, char *message);
	void on_message_received(char *device_name, char *property_name, int property_state, char *message);
	void on_blobs_changed(bool status);
	void on_save_noname_images_changed(bool status);
	void on_restore_window_size_changed(bool status);
	void on_compact_window_layout_changed(bool enabled);
	void on_require_confirmtion(bool status);
	void on_bonjour_changed(bool status);
	void on_use_suffix_changed(bool status);
	void on_use_state_icons_changed(bool status);
	void on_use_system_locale_changed(bool status);
	void on_sound_notifications_nosound();
	void on_sound_notifications_warning();
	void on_sound_notifications_all();
	void on_log_error();
	void on_log_info();
	void on_log_debug();
	void on_log_trace();
	void on_image_save_act();
	void on_service_config_act();
	void on_start_control_panel_act();
	void on_output_settings_act();
	void on_acl_load_act();
	void on_acl_append_act();
	void on_acl_save_act();
	void on_acl_clear_act();
	void on_servers_act();
	void on_exit_act();
	void on_about_act();
	void on_user_guide_act();
	void on_save_config(ConfigItem configItem);
	void on_load_config(ConfigItem configItem);
	void on_delete_config(ConfigItem configItem);
	void on_config_agent_changed(QString configAgent);

	void on_imager_cb_changed(int balance);
	void on_imager_stretch_changed(int level);
	void on_imager_debayer_changed(uint32_t bayer_pat);
	void on_guider_cb_changed(int balance);
	void on_guider_stretch_changed(int level);

	void on_antialias_view(bool status);
	void on_statistics_show(bool enabled);
	void on_imager_show_reference(bool status);
	void on_antialias_guide_view(bool status);
	void on_create_preview(indigo_property *property, indigo_item *item, bool save_blob);
	void on_obsolete_preview(indigo_property *property, indigo_item *item);
	void on_remove_preview(indigo_property *property, indigo_item *item);

	void on_agent_selected(int index);
	void on_wheel_selected(int index);
	void on_focuser_selected(int index);
	void on_camera_selected(int index);
	void on_ccd_mode_selected(int index);
	void on_ccd_image_format_selected(int index);
	void on_frame_type_selected(int index);
	void on_imager_dithering_enable(int state);
	void on_dither_strategy_selected(int index);
	void on_agent_guider_dithering_changed(int index);
	void on_agent_imager_dithering_changed(int index);
	void on_filter_selected(int index);
	void on_cooler_onoff(bool state);
	void on_temperature_set(double value);
	void on_agent_imager_gain_changed(int value);
	void on_agent_imager_offset_changed(int value);
	void on_object_name_changed(const QString &object_name);
	void on_save_image_on_server(int state);
	void on_keep_image_on_server(int state);
	void on_sync_remote_files(bool clicked);
	void on_remove_synced_remote_files(bool clicked);

	void on_scripting_agent_selected(int index);

	void on_focus_start_stop(bool clicked);
	void on_focus_preview_start_stop(bool clicked);
	void on_focus_mode_selected(int index);
	void on_focus_estimator_selected(int index);
	void on_selection_changed(double value);
	void on_focuser_selection_radius_changed(int value);
	void on_focuser_selection_star_count_changed(int value);
	void on_focuser_clear_selection(bool clicked);
	void on_focuser_position_changed();
	void on_image_right_click(double x, double y, Qt::KeyboardModifiers modifiers);
	void on_image_right_click_ra_dec(double ra, double dec, double telescope_ra, double telescope_dec, Qt::KeyboardModifiers mdifiers);
	void on_focus_in(bool clicked);
	void on_focus_out(bool clicked);
	void on_focuser_subframe_changed(int index);
	void on_focuser_backlash_changed(int value);
	void on_focuser_bl_overshoot_changed(double value);
	void on_focuser_failreturn_changed(int state);
	void on_focuser_reverse_changed(int index);
	void on_focuser_temp_compensation_changed(int state);
	void on_focuser_temp_compensation_steps_changed(int value);
	void on_guider_agent_selected(int index);
	void on_guider_camera_selected(int index);
	void on_guider_selected(int index);
	void on_guider_selection_changed(double value);
	void on_guider_subframe_changed(int index);
	void on_guider_selection_radius_changed(int value);
	void on_guider_selection_star_count_changed(int value);
	void on_guider_edge_clipping_changed(int value);
	void on_guider_image_right_click(double x, double y);
	void on_guider_preview_start_stop(bool clicked);
	void on_guider_calibrate_start_stop(bool clicked);
	void on_guider_reset_ppec(bool clicked);
	void on_guider_guide_start_stop(bool clicked);
	void on_guider_stop(bool clicked);
	void on_detection_mode_selected(int index);
	void on_dec_guiding_selected(int index);
	void on_ra_correction_mode_selected(int index);
	void on_dec_correction_mode_selected(int index);
	void on_guider_clear_selection(bool clicked);
	void on_guider_ccd_mode_selected(int index);
	void on_agent_guider_gain_changed(int value);
	void on_agent_guider_offset_changed(int value);
	void on_agent_guider_focal_length_changed(int value);
	void on_agent_imager_binning_changed(int value);

	void on_guider_agent_exposure_changed(double value);
	void on_guider_agent_callibration_changed(double value);
	void on_guider_reverse_dec_changed(int state);
	void on_guider_target_plot_changed(int index);
	void on_guider_apply_backlash_changed(int state);
	void on_guider_agent_pulse_changed(double value);
	void on_guider_agent_pi_aggressivity_changed(int value);
	void on_change_guider_agent_i_gain_changed(double value);
	void on_change_guider_agent_is_changed(int value);
	void on_guider_agent_hyst_aggressivity_changed(int value);
	void on_guider_agent_lt_aggressivity_changed(int value);
	void on_guider_agent_hyst_hysteresis_changed(int value);
	void on_guider_agent_rswitch_aggressivity_changed(int value);
	void on_guider_agent_rswitch_fast_threshild_changed(double value);
	void on_guider_agent_ppec_changed(int value);
	void on_guider_agent_mkgp_changed(int value);
	void on_preview_mode_off();
	void on_preview_mode_fine_guider();
	void on_preview_mode_normal_guider();
	void on_preview_mode_coarse_guider();
	void on_preview_mode_fine_all();
	void on_preview_mode_normal_all();
	void on_preview_mode_coarse_all();
	void on_guide_show_rd_drift();
	void on_guide_show_rd_s_drift();
	void on_guide_show_rd_pulse();
	void on_guide_show_xy_drift();
	void on_guide_rmse_session();
	void on_guide_rmse_short_term();
	void on_guider_save_log(bool status);
	void on_indigo_save_log(bool status);

	void on_mount_agent_selected(int index);
	void on_mount_selected(int index);
	void on_mount_goto(int index);
	void on_mount_sync(int index);
	void on_mount_abort(int index);
	void on_mount_track(int state);
	void on_mount_park(int state);
	void on_mount_home(int state);
	void on_mount_move_north();
	void on_mount_stop_north();
	void on_mount_move_south();
	void on_mount_stop_south();
	void on_mount_move_east();
	void on_mount_stop_east();
	void on_mount_move_west();
	void on_mount_stop_west();
	void on_mount_set_guide_rate(int state);
	void on_mount_set_center_rate(int state);
	void on_mount_set_find_rate(int state);
	void on_mount_set_max_rate(int state);
	void on_mount_gps_selected(int index);
	void on_mount_coord_source_selected(int index);
	void on_mount_sync_time(int state);
	void on_mount_set_coordinates_to_agent();
	void on_mount_solve_and_center();
	void on_mount_solve_and_sync();
	void on_mount_precise_goto();
	void on_mount_joystick_selected(int index);
	void on_trigger_solve();
	void on_solver_load_coords();
	void on_mount_polar_align();
	void on_mount_polar_align_stop();
	void on_mount_recalculate_polar_error();
	void on_image_source2_selected(int index);
	void on_image_source3_selected(int index);

	void on_rotator_selected(int index);
	void on_dome_selected(int index);
	void on_dome_park(bool clicked);
	void on_dome_shutter(bool clicked);
	void on_dome_az_goto();
	void on_dome_az_sync();
	void on_dome_ccw_move();
	void on_dome_cw_move();
	void on_dome_slaving(bool clicked);
	void on_rotator_reverse_changed(bool clicked);
	void on_rotator_derotate(bool clicked);
	void on_rotator_position_changed();
	void on_rotator_sync();
	void on_rotator_position_picked(double angle);
	void on_rotator_position_edited();
	void on_rotator_plus_move();
	void on_rotator_minus_move();

	void on_solver_agent_selected(int index);
	void on_solver_ra_dec_hints_changed(bool clicked);
	void on_solver_hints_changed(int value);
	void on_solver_hints_changed(double value);
	void on_solver_hints_changed();
	void on_image_source1_selected(int index);
	void on_solver_filter_selected(int index);
	void on_solver_agent_astrometry();
	void on_solver_agent_platesolver();
	void on_object_selected();
	void on_object_clicked(QListWidgetItem *item);
	void on_object_search_changed(const QString &obj_name);
	void on_object_search_entered();
	void on_custom_object_add();
	void on_custom_object_added(CustomObject object);
	void on_custom_object_remove();
	void on_custom_objects_only_checked(bool checked);
	void on_mount_agent_set_pa_settings(double value);
	void on_mount_agent_set_pa_refraction(bool clicked);

	void on_recalculate_exposure();
	void on_request_sequence();

	void on_tab_changed(int index);

	void onTelescopeSubTabChanged(int subTabIndex);

	void on_sky_map_object_selected(const QString &name, double ra, double dec);
	void on_sky_map_goto(const QString &name, double ra, double dec);
	void on_sky_map_layers_changed();
	void on_sky_map_status_changed(const QString &status);
	void on_sky_map_frame_angle_changed(double angle);

	void on_custom_object_populate() {
		QString ra_str(indigo_dtos(m_mount_ra, "%d:%02d:%04.1f"));
		QString dec_str(indigo_dtos(m_mount_dec, "%d:%02d:%04.1f"));
		m_add_object_dialog->populate(QString(), ra_str, dec_str, -100, QString());
	}

	void on_set_enabled(QWidget *widget, bool enabled) {
		widget->setEnabled(enabled);
	};

	void on_show(QWidget *widget, bool show) {
		if(show) {
			widget->show();
		} else {
			widget->hide();
		}
	};

	void on_configure_corr_response(QLabel *label, QWidget *bar, bool reported, QString text, QString tooltip) {
		bar->setVisible(reported);
		if (reported) {
			// keep the verdict narrow so it aligns with the bar next to it
			label->setFixedWidth(50);
		} else {
			// no bar to align with: let the label expand to fit the full text
			label->setMinimumWidth(50);
			label->setMaximumWidth(QWIDGETSIZE_MAX);
		}
		label->setText(text);
		label->setToolTip(tooltip);
	};

	void on_set_text(QLabel *widget, QString text) {
		widget->setText(text);
	};

	void on_set_tooltip(QWidget *widget, QString tooltip) {
		widget->setToolTip(tooltip);
	};

	void on_set_special_value_text(QAbstractSpinBox *widget, QString text) {
		widget->setSpecialValueText(text);
	};

	void on_set_button_icon(QToolButton *widget, QString resource) {
		widget->setIcon(QIcon(resource));
	};

	void on_set_text(QLineEdit *widget, QString text) {
		widget->setText(text);
	};

	void on_set_text(QPushButton *widget, QString text) {
		widget->setText(text);
	};

	void on_set_text(QCheckBox *widget, QString text) {
		widget->setText(text);
	};

	void on_set_spinbox_value(QSpinBox *widget, double value) {
		widget->blockSignals(true);
		widget->setValue(value);
		widget->blockSignals(false);
	};

	void on_set_spinbox_value(QDoubleSpinBox *widget, double value) {
		widget->blockSignals(true);
		widget->setValue(value);
		widget->blockSignals(false);
	};

	void on_set_rotator_position(double angle, bool busy) {
		m_rotator_view->setPosition(angle);
		if (busy) {
			m_rotator_view->setBusy();
		} else {
			m_rotator_view->setOK();
		}
	}

	void on_set_rotator_target(double angle) {
		m_rotator_view->setTarget(angle);
	}

	void on_set_rotator_target_visible(bool visible) {
		m_rotator_view->setTargetVisible(visible);
	}

	void on_set_rotator_pick_enabled(bool enabled) {
		m_rotator_view->setPickEnabled(enabled);
	}

	void on_set_rotator_limits(double minimum, double maximum) {
		m_rotator_view->setLimits(minimum, maximum);
	}

	void on_set_rotator_reversed(bool reversed) {
		m_rotator_view->setReversed(reversed);
	}

	void on_set_dome_type(int type) {
		m_dome_view->setDomeType((DomeView::DomeType)type);
	}

	void on_set_dome_dimensions(double radius, double shutter_width, double offset_ns, double offset_ew, double offset_vertical, double ota_offset) {
		m_dome_view->setDomeDimensions(radius, shutter_width, offset_ns, offset_ew, offset_vertical, ota_offset);
	}

	void on_set_dome_azimuth(double azimuth, bool busy) {
		m_dome_view->setDomeAzimuth(azimuth);
		if (busy) {
			m_dome_view->setDomeBusy();
		} else {
			m_dome_view->setDomeOK();
		}
	}

	void on_set_dome_shutter(double position, bool busy) {
		m_dome_view->setShutterPosition(position);
		if (busy) {
			m_dome_view->setShutterBusy();
		} else {
			m_dome_view->setShutterOK();
		}
	}

	void on_set_dome_telescope(double azimuth, double altitude) {
		m_dome_view->setTelescopeCoordinates(azimuth, altitude);
	}

	void on_set_dome_side_of_pier(int side) {
		m_dome_view->setSideOfPier((DomeView::SideOfPier)side);
	}

	void on_set_dome_latitude(double latitude) {
		m_dome_view->setLatitude(latitude);
	}

	void on_set_dome_optics(double aperture, double tube_length) {
		m_dome_view->setApertureDiameter(aperture);
		m_dome_view->setTubeLength(tube_length);
	}

	void on_set_sky_map_telescope(double ra, double dec, double target_ra, double target_dec, bool slewing) {
		m_sky_map_view->setTelescopeCoordinates(ra, dec, target_ra, target_dec, slewing);
	}

	void on_clear_sky_map_telescope() {
		m_sky_map_view->clearTelescope();
	}

	void on_set_sky_map_location(double latitude, double longitude) {
		m_sky_map_view->setLocation(latitude, longitude);
	}

	void on_clear_sky_map_location() {
		m_sky_map_view->clearLocation();
	}

	void on_set_sky_map_lens_frame(double width, double height) {
		m_sky_map_lens_frame_width = width;
		m_sky_map_lens_frame_height = height;
		update_sky_map_frame();
	}

	void on_set_sky_map_solved_frame(double width, double height, double angle);

	void on_set_checkbox_checked(QCheckBox *widget, bool checked) {
		widget->blockSignals(true);
		widget->setChecked(checked);
		widget->blockSignals(false);
	}

	void on_set_checkbox_state(QCheckBox *widget, int state) {
		widget->blockSignals(true);
		widget->setCheckState((Qt::CheckState)state);
		widget->blockSignals(false);
	}

	void on_set_widget_state(QWidget *widget, int state) {
		switch (state) {
			case INDIGO_IDLE_STATE:
				set_idle(widget);
				break;
			case INDIGO_OK_STATE:
				set_ok(widget);
				break;
			case INDIGO_BUSY_STATE:
				set_busy(widget);
				break;
			case INDIGO_ALERT_STATE:
				set_alert(widget);
				break;
			case AIN_OK_STATE:
				set_ok2(widget);
				break;
			case AIN_DISABLED_STATE:
				set_disabled(widget);
				break;
		}
	};

	void on_set_lcd(QLCDNumber *widget, QString text, int state) {
		switch (state) {
			case INDIGO_IDLE_STATE:
				set_idle(widget);
				break;
			case INDIGO_OK_STATE:
				set_ok(widget);
				break;
			case INDIGO_BUSY_STATE:
				set_busy(widget);
				break;
			case INDIGO_ALERT_STATE:
				set_alert(widget);
				break;
		}
		widget->display(text);
	};

	void on_set_guider_label(int state, const char *text) {
		if (text) m_guider_viewer->getTextLabel()->setText(text);
		switch (state) {
			case INDIGO_IDLE_STATE:
				set_idle(m_guider_viewer->getTextLabel());
				break;
			case INDIGO_OK_STATE:
				set_ok2(m_guider_viewer->getTextLabel());
				break;
			case INDIGO_BUSY_STATE:
				set_busy(m_guider_viewer->getTextLabel());
				break;
			case INDIGO_ALERT_STATE:
				set_alert(m_guider_viewer->getTextLabel());
				break;
		}
	};

	void on_configure_spinbox(QSpinBox *widget, indigo_item *item, int perm) {
		configure_spinbox_int(widget, item, perm);
	};

	void on_configure_spinbox(QDoubleSpinBox *widget, indigo_item *item, int perm) {
		configure_spinbox_double(widget, item, perm);
	};

	void on_set_combobox_current_text(QComboBox *combobox, const QString &item) {
		combobox->setCurrentText(item);
	};

	void on_set_combobox_current_index(QComboBox *combobox, int index) {
		combobox->setCurrentIndex(index);
	};

	void on_clear_combobox(QComboBox *combobox) {
		combobox->clear();
	};

	void on_add_combobox_item(QComboBox *combobox, const QString &item, const QString& data) {
		if (combobox->findText(item) < 0) {
			combobox->addItem(item, data);
			indigo_debug("[ADD] %s\n", item.toUtf8().data());
		} else {
			indigo_debug("[DUPLICATE] %s\n", item.toUtf8().data());
		}
	};

	void on_remove_combobox_item(QComboBox *combobox, int index) {
		combobox->removeItem(index);
	};

	void on_set_lineedit_text(QLineEdit *line_edit, const QString &text) {
		line_edit->blockSignals(true);
		line_edit->setText(text);
		line_edit->blockSignals(false);
	};

private:
	QTextEdit* mLog;
	QTabWidget *m_tools_tabbar;

	bool is_control_panel_running;

	// layouts
	QVBoxLayout *m_property_layout;
	QVBoxLayout *m_form_layout;

	// Capture tab
	QComboBox *m_agent_imager_select;
	QComboBox *m_camera_select;
	QComboBox *m_wheel_select;
	QComboBox *m_frame_type_select;
	QComboBox *m_frame_format_select;
	QComboBox *m_frame_size_select;
	QCheckBox *m_imager_dither_cbox;
	QComboBox *m_dither_strategy_select;
	QSpinBox  *m_roi_x, *m_roi_w;
	QSpinBox  *m_roi_y, *m_roi_h;
	QSpinBox  *m_dither_aggr;
	QSpinBox  *m_dither_to;
	QSpinBox  *m_dither_skip;
	QSpinBox  *m_imager_gain;
	QSpinBox  *m_imager_offset;
	QDoubleSpinBox *m_exposure_time;
	QDoubleSpinBox *m_exposure_delay;
	QSpinBox *m_frame_count;
	QComboBox *m_filter_select;
	QSpinBox *m_frame_delay;
	QLineEdit *m_object_name;
	QPushButton *m_pause_button;
	QPushButton *m_abort_exposure_button;
	QProgressBar *m_exposure_progress;
	QProgressBar *m_process_progress;
	QLabel *m_download_label;
	QMovie *m_download_spinner;
	QDoubleSpinBox *m_set_temp;
	QLineEdit *m_current_temp;
	QLineEdit *m_cooler_pwr;
	QCheckBox *m_cooler_onoff;
	QPushButton *m_exposure_button;
	QPushButton *m_preview_button;
	QDoubleSpinBox *m_preview_exposure_time;
	QCheckBox *m_save_image_on_server_cbox;
	QCheckBox *m_keep_image_on_server_cbox;
	QPushButton *m_sync_files_button;
	QPushButton *m_remove_synced_files_button;
	QProgressBar *m_download_progress;
	QLabel *m_server_disk_usage_label;
	QString m_remote_object_name;
	QStringList m_files_to_download;
	QStringList m_files_to_remove;

	// INDIGO property values for filename placeholder substitution.
	// Updated from property-change handlers and read in save_blob_item_with_prefix.
	// All access happens on the Qt GUI thread (BlockingQueuedConnection /
	// QueuedConnection), so no explicit synchronization is required.
	struct FilenameContext {
		double  exposure_time             = 0.0;  // %E / %nE
		double  set_temp                  = 0.0;  // %T / %nT
		bool    cooler_on                 = false; // guard for %T
		bool    cooler_controls_available = false; // guard for %T
		int     roi_w                     = 0;     // %R
		int     roi_h                     = 0;     // %R
		int     bin_x                     = 1;     // %B
		int     bin_y                     = 1;     // %B
		int     gain                      = 0;     // %G
		int     offset                    = 0;     // %O
		int     focus_pos                 = 0;     // %P
		QString filter_name;                       // %C
		QString frame_type;                        // %F
		QString object_name;                       // %o
	};
	FilenameContext m_fn_ctx, m_fn_ctx_snapshot;


	// Sequence tabbar
	QComboBox *m_agent_scripting_select;
	QProgressBar *m_seq_exposure_progress;
	QProgressBar *m_seq_batch_progress;
	QProgressBar *m_seq_sequence_progress;
	QPushButton *m_seq_start_button;
	QPushButton *m_seq_pause_button;
	QPushButton *m_seq_reset_button;
	QPushButton *m_seq_abort_button;
	QLabel *m_seq_esimated_duration;
	QLabel *m_imager_status_label;
	QString m_sequencer_code;

	// Focuser tabbar
	QComboBox *m_focuser_select;
	QComboBox *m_focus_mode_select;
	QComboBox *m_focus_estimator_select;
	QDoubleSpinBox  *m_star_x;
	QDoubleSpinBox  *m_star_y;
	QSpinBox  *m_focus_star_radius;
	QSpinBox  *m_focus_star_count;
	QComboBox *m_focuser_subframe_select;
	QComboBox *m_focuser_reverse_select;
	QLabel    *m_initial_step_label;
	QSpinBox  *m_initial_step;
	QLabel    *m_final_step_label;
	QSpinBox  *m_final_step;
	QSpinBox  *m_ucurve_step;
	QSpinBox  *m_ucurve_samples;
	QSpinBox  *m_focus_backlash;
	QDoubleSpinBox  *m_focus_bl_overshoot;
	QSpinBox  *m_focus_stack;
	QSpinBox  *m_focus_position;
	QLabel    *m_focus_position_label;
	QToolButton *m_focus_position_button;
	QSpinBox  *m_focus_steps;
	QLabel    *m_FWHM_label;
	QLabel    *m_HFD_label;
	QLabel    *m_bahtinov_label;
	QLabel    *m_peak_label;
	QLabel    *m_contrast_label;
	QLabel    *m_drift_label;
	QCheckBox *m_focuser_failreturn_cbox;
	QDoubleSpinBox *m_focuser_exposure_time;
	QPushButton *m_focusing_button;
	QPushButton *m_focusing_abort_button;
	QToolButton *m_focusing_in_button;
	QToolButton *m_focusing_out_button;
	QPushButton *m_focusing_preview_button;
	QProgressBar *m_focusing_progress;
	FocusGraph *m_focus_graph;
	QLabel     *m_focus_graph_label;
	QFrame     *m_hfd_stats_frame;
	QFrame     *m_contrast_stats_frame;
	QFrame     *m_bahtinov_stats_frame;
	QVector<double> m_focus_hfd_data;
	QVector<double> m_focus_contrast_data;
	QVector<double> m_focus_bahtinov_data;
	QVector<double> *m_focus_display_data;
	QLineEdit *m_focuser_temperature;
	QCheckBox *m_temperature_compensation_cbox;
	QFrame    *m_temperature_compensation_frame;
	QSpinBox  *m_focuser_temperature_compensation_steps;
	int       m_max_focus_stars;

	bool m_has_clear_focuser_selection;
	bool m_batch_running;
	LiveStacker *m_stacker;

	// Guider tab
	QComboBox *m_agent_guider_select;
	QComboBox *m_guider_camera_select;
	QDoubleSpinBox  *m_guider_exposure;
	QDoubleSpinBox  *m_guider_delay;
	QComboBox *m_guider_select;
	QDoubleSpinBox  *m_guide_star_x;
	QDoubleSpinBox  *m_guide_star_y;
	QSpinBox  *m_guide_star_radius;
	QSpinBox  *m_guide_star_count;
	QSpinBox  *m_guide_edge_clipping;
	QComboBox *m_guider_subframe_select;
	QComboBox *m_guider_frame_size_select;
	QSpinBox  *m_guider_gain;
	QSpinBox  *m_guider_offset;
	QDoubleSpinBox  *m_guider_focal_lenght;
	QSpinBox  *m_imager_bin_x;
	QSpinBox  *m_imager_bin_y;
	QCheckBox *m_guider_reverse_dec_cbox;
	QComboBox *m_guider_plot_select;

	QDoubleSpinBox  *m_guide_cal_step;
	QSpinBox  *m_guide_cal_steps;
	QSpinBox  *m_guide_cal_drift;
	QDoubleSpinBox  *m_guide_rotation;
	QDoubleSpinBox  *m_guide_ra_speed;
	QDoubleSpinBox  *m_guide_dec_speed;
	QDoubleSpinBox  *m_guide_dec_backlash;
	QCheckBox *m_guider_apply_backlash_cbox;
	QDoubleSpinBox  *m_guide_min_error;
	QDoubleSpinBox  *m_guide_min_pulse;
	QDoubleSpinBox  *m_guide_max_pulse;

	QLabel *m_guide_ra_param1_label;
	QLabel *m_guide_ra_param2_label;
	QLabel *m_guide_dec_param1_label;
	QLabel *m_guide_dec_param2_label;
	QLabel *m_pi_i_stack_label;

	QSpinBox  *m_pi_guide_ra_aggr;
	QSpinBox  *m_pi_guide_dec_aggr;
	QDoubleSpinBox  *m_pi_guide_i_gain_ra;
	QDoubleSpinBox  *m_pi_guide_i_gain_dec;
	QSpinBox  *m_guide_is;

	QSpinBox  *m_hyst_guide_ra_aggr;
	QSpinBox  *m_hyst_guide_dec_aggr;
	QSpinBox  *m_hyst_guide_hysteresis_ra;
	QSpinBox  *m_hyst_guide_hysteresis_dec;

	QSpinBox  *m_lt_guide_ra_aggr;
	QSpinBox  *m_lt_guide_dec_aggr;

	QSpinBox  *m_rswitch_guide_dec_aggr;
	QDoubleSpinBox  *m_rswitch_fast_threshild;

	QSpinBox  *m_ppec_guide_reactive_gain_ra;
	QSpinBox  *m_ppec_guide_pred_gain_ra;
	QSpinBox  *m_ppec_guide_period_ra;
	QSpinBox  *m_mkgp_guide_reactive_gain_ra;
	QSpinBox  *m_mkgp_guide_pred_gain_ra;
	QSpinBox  *m_mkgp_guide_period_ra;
	QSpinBox  *m_mkgp_guide_period2_ra;

	FocusGraph *m_guider_graph;
	SimplePlot *m_guider_target;
	QWidget *m_guider_plot_container;
	QVector<double> m_drift_data_ra;
	QVector<double> m_drift_data_dec;
	QVector<double> m_drift_data_dec_s;
	QVector<double> m_drift_data_ra_s;
	QVector<double> m_pulse_data_ra;
	QVector<double> m_pulse_data_dec;
	QVector<double> m_drift_data_x;
	QVector<double> m_drift_data_y;
	QVector<double> m_dither_data;
	QVector<double> *m_guider_data_1;
	QVector<double> *m_guider_data_2;
	int m_guider_frame_count;
	QLabel *m_guider_graph_label;
	QLabel *m_guider_rd_drift_label;
	QLabel *m_guider_xy_drift_label;
	QLabel *m_guider_pulse_label;
	QLabel *m_guider_rmse_label;
	QLabel *m_guider_rmse_mode_label;
	BalanceBar *m_guider_corr_response_ra_bar;
	BalanceBar *m_guider_corr_response_dec_bar;
	QLabel *m_guider_corr_response_ra_label;
	QLabel *m_guider_corr_response_dec_label;
	QPushButton *m_guider_guide_button;
	QPushButton *m_guider_preview_button;
	QPushButton *m_guider_calibrate_button;
	QPushButton *m_guider_stop_button;
	QLabel *m_guider_gp_model_header_label;
	QLabel *m_guider_gp_learning_label;
	QLabel *m_guider_gp_period_caption_label;
	QLabel *m_guider_gp_period_label;
	QLabel *m_guider_gp_period2_label;
	QToolButton *m_ppec_reset_button;

	QComboBox *m_detection_mode_select;
	QComboBox *m_dec_guiding_select;

	QComboBox *m_ra_correction_mode_select;
	QComboBox *m_dec_correction_mode_select;

	enum GuiderCorrectionMode {
		GUIDER_CORRECTION_UNKNOWN = 0,
		GUIDER_CORRECTION_PI,
		GUIDER_CORRECTION_HYSTERESIS,
		GUIDER_CORRECTION_LINEAR_TREND,
		GUIDER_CORRECTION_RESIST_SWITCH,
		GUIDER_CORRECTION_PPEC,
		GUIDER_CORRECTION_MKGP
	};
	GuiderCorrectionMode m_ra_correction_mode;
	GuiderCorrectionMode m_dec_correction_mode;

	FILE *m_guide_log;
	int m_guider_process;

	bool m_has_clear_guider_selection;

	// Telescope tab
	QComboBox *m_agent_mount_select;
	QComboBox *m_mount_select;
	QLCDNumber *m_mount_ra_label;
	QLCDNumber *m_mount_dec_label;
	double m_mount_ra;
	double m_mount_dec;
	QLabel *m_mount_lst_label;
	QLabel *m_mount_az_label;
	QLabel *m_mount_alt_label;
	QLabel *m_mount_ttr_label;
	QLabel *m_mount_side_of_pier_label;
	QLabel *m_mount_meridian_flip_label;
	QLineEdit *m_mount_ra_input;
	QLineEdit *m_mount_dec_input;
	QPushButton *m_mount_goto_button;
	QPushButton *m_mount_sync_button;
	QPushButton *m_mount_abort_button;
	QCheckBox *m_mount_track_cbox;
	QCheckBox *m_mount_park_cbox;
	QCheckBox *m_mount_home_cbox;
	QCheckBox *m_mount_guide_rate_cbox;
	QCheckBox *m_mount_center_rate_cbox;
	QCheckBox *m_mount_find_rate_cbox;
	QCheckBox *m_mount_max_rate_cbox;
	QComboBox *m_mount_gps_select;
	QComboBox *m_mount_rotator_select;
	QComboBox *m_mount_joystick_select;
	QComboBox *m_mount_coord_source_select;
	QLabel *m_mount_latitude;
	QLabel *m_mount_longitude;
	QLabel *m_mount_elevation;
	QLabel *m_mount_utc;
	QLineEdit *m_mount_lat_input;
	QLineEdit *m_mount_lon_input;
	QCheckBox *m_mount_sync_time_cbox;
	QLabel *m_gps_latitude;
	QLabel *m_gps_longitude;
	QLabel *m_gps_elevation;
	QLabel *m_gps_utc;
	QLabel *m_gps_status;
	QListWidget *m_object_list;
	QLineEdit *m_object_search_line;
	QCheckBox *m_custom_objects_only_cbox;
	QToolButton *m_add_object_button;
	QToolButton *m_remove_object_button;

	QPushButton *m_mount_precise_goto_button;
	QPushButton *m_mount_solve_and_center_button;
	QPushButton *m_mount_solve_and_sync_button;

	QComboBox *m_rotator_select;
	RotatorView *m_rotator_view;
	QCheckBox *m_rotator_reverse_cbox;
	QLabel *m_rotator_position_label;
	QDoubleSpinBox *m_rotator_position;
	QToolButton *m_rotator_position_button;
	QToolButton *m_rotator_sync_button;
	QDoubleSpinBox *m_rotator_relative;
	QToolButton *m_rotator_minus_button;
	QToolButton *m_rotator_plus_button;

	QLabel *m_derotation_status_label;
	QLabel *m_rotator_pa_label;
	QLabel *m_rotator_ror_label;
	QCheckBox *m_rotator_derotate_cbox;

	/* What the dome reports, set as its properties are defined - they decide
	   which dome the view draws. */
	bool m_have_dome = false;
	bool m_have_azimuth = false;
	bool m_wide_slit = false;

	QComboBox *m_dome_select;
	DomeView *m_dome_view;
	QCheckBox *m_dome_park_cbox;
	QCheckBox *m_dome_shutter_cbox;
	QLabel *m_dome_az_label;
	QDoubleSpinBox *m_dome_az;
	QToolButton *m_dome_az_goto_button;
	QToolButton *m_dome_az_sync_button;
	QDoubleSpinBox *m_dome_relative;
	QToolButton *m_dome_ccw_button;
	QToolButton *m_dome_cw_button;
	QCheckBox *m_dome_slaving_cbox;
	QLabel *m_dome_slaving_status_label;

	/* The sky map is an overlay of the image viewer, shown while the "Sky map"
	   tab of the telescope tab is selected - the tab has its options. */
	QTabWidget *m_telescope_tabbar = nullptr;
	SkyMapView *m_sky_map_view = nullptr;
	QWidget *m_sky_map_tab = nullptr;
	QLabel *m_sky_map_status_label = nullptr;
	QCheckBox *m_sky_map_constellation_lines_cbox;
	QCheckBox *m_sky_map_constellation_names_cbox;
	QCheckBox *m_sky_map_grid_cbox;
	QCheckBox *m_sky_map_deep_sky_cbox;
	QCheckBox *m_sky_map_labels_cbox;
	QCheckBox *m_sky_map_ground_cbox;
	QCheckBox *m_sky_map_frame_cbox;
	QLabel *m_sky_map_frame_label = nullptr;
	QDoubleSpinBox *m_sky_map_frame_angle = nullptr;
	double m_sky_map_lens_frame_width = 0;    /* degrees, CCD_LENS_FOV */
	double m_sky_map_lens_frame_height = 0;
	double m_sky_map_solved_frame_width = 0;  /* degrees, the last plate solve */
	double m_sky_map_solved_frame_height = 0;

	//QCheckBox *m_mount_use_solver_cbox;
	QComboBox *m_solver_source_select2;
	QDoubleSpinBox *m_solver_exposure2;
	QLabel *m_solver_status_label2;
	QLabel *m_pa_status_label;

	//Solver agent
	QComboBox *m_agent_solver_select;
	QComboBox *m_solver_source_select1;
	QComboBox *m_solver_filter_select;
	QDoubleSpinBox *m_solver_exposure1;
	QPushButton *m_solve_button;
	QToolButton *m_load_coords_button;
	QLabel *m_solver_ra_solution;
	QLabel *m_solver_dec_solution;
	QLabel *m_solver_angle_solution;
	QLabel *m_solver_scale_solution;
	QLabel *m_solver_fsize_solution;
	QLabel *m_solver_parity_solution;
	QLabel *m_solver_usedindex_solution;
	QLabel *m_solver_status_label1;

	QLineEdit *m_solver_ra_hint;
	QLineEdit *m_solver_dec_hint;
	QDoubleSpinBox *m_solver_radius_hint;
	QDoubleSpinBox *m_solver_scale_hint;
	QSpinBox *m_solver_ds_hint;
	QSpinBox *m_solver_parity_hint;
	QSpinBox *m_solver_depth_hint;
	QSpinBox *m_solver_tlimit_hint;
	QString m_last_solver_source;
	// the Solver tab source is related once the solver is idle again
	bool m_solver_source_pending = false;

	// solver agent switch: the servers still switching, true when the new driver is already requested
	QSet<QString> m_solver_servers;
	QHash<QString, bool> m_solver_switch_pending;
	int m_solver_switch_target = AIN_SOLVER_ASTROMETRY;
	bool m_solver_switch_succeeded = false;
	QTimer *m_solver_switch_timer = nullptr;
	QAction *m_solver_astrometry_act = nullptr;
	QAction *m_solver_platesolver_act = nullptr;

	QComboBox *m_solver_source_select3;
	QDoubleSpinBox *m_solver_exposure3;
	QDoubleSpinBox *m_pa_move_ha;
	/*
	QCheckBox *m_pa_use_initial_cbox;
	QLineEdit *m_pa_dec_input;
	QLineEdit *m_pa_ha_input;
	*/
	QPushButton *m_mount_start_pa_button;
	QPushButton *m_mount_recalculate_pe_button;
	QPushButton *m_mount_pa_stop_button;
	QCheckBox *m_pa_refraction_cbox;
	QLabel *m_pa_error_az_label;
	QLabel *m_pa_error_alt_label;
	QLabel *m_pa_error_label;
	PolarAlignmentWidget* m_polarAlignWidget;

	QMutex m_property_mutex;

	int m_stderr;

	// Image viewer
	ImageViewer *m_imager_viewer;
	ImageViewer *m_guider_viewer;
	QWidget *m_visible_viewer;
	ImageViewer *m_seq_imager_viewer;

	indigo_item *m_indigo_item;

	IndigoSequence *m_sequence_editor2;

	QString m_image_key;
	QString m_guider_key;

	QIndigoServers *mIndigoServers;
	QServiceModel *mServiceModel;

	CustomObjectModel *m_custom_object_model;
	QAddCustomObject *m_add_object_dialog;
	QConfigDialog *m_config_dialog;

	char m_image_path[PATH_LEN];
	//char *m_image_formrat;
	QString m_selected_filter;

	QString m_last_remote_image_file;

	void window_log(const char *message, int state = INDIGO_OK_STATE);

	void change_jpeg_settings_property(
		const char *agent,
		const int jpeg_quality,
		const double target_bg,
		const double clipping_point,
		const int ref_channel
	);

	void configure_spinbox_int(QSpinBox *widget, indigo_item *item, int perm);
	void configure_spinbox_double(QDoubleSpinBox *widget, indigo_item *item, int perm);

	void create_focuser_tab(QFrame *capture_frame);
	void create_imager_tab(QFrame *camera_frame);
	void create_sequence_tab(QFrame *sequence_frame);
	void create_guider_tab(QFrame *guider_frame);
	void create_telescope_tab(QFrame *solver_frame);
	void create_solver_tab(QFrame *telescope_frame);

	void load_sequencer_code();

	void change_config_agent_load(const char *agent, const char *config, bool unload) const;
	void change_config_agent_save(const char *agent, const char *config, bool autosave) const;
	void change_config_agent_delete(const char *agent, const char *config) const;
	void change_ccd_frame_property(const char *agent) const;
	void change_guider_ditherung_strategy_property(const char *agent) const;
	void change_ccd_exposure_property(const char *agent, QDoubleSpinBox *exp_time) const;
	void change_solver_exposure_settings_property(const char *agent, QDoubleSpinBox *exp_time) const;
	void change_ccd_abort_exposure_property(const char *agent) const;
	void change_ccd_mode_property(const char *agent, QComboBox *frame_size_select) const;
	void change_ccd_image_format_property(const char *agent) const;
	void change_ccd_frame_type_property(const char *agent) const;
	void change_agent_start_process(const char *agent, const char *item) const;
	void change_agent_batch_property(const char *agent) const;
	void change_agent_batch_property_for_focus(const char *agent) const;
	void change_agent_start_exposure_property(const char *agent) const;
	void change_agent_start_sequence_property(const char *agent) const;
	void change_agent_pause_process_property(const char *agent, bool wait_exposure, bool enable = true) const;
	void change_agent_abort_process_property(const char *agent) const;
	void change_wheel_slot_property(const char *agent) const;
	void change_cooler_onoff_property(const char *agent) const;
	void change_ccd_temperature_property(const char *agent) const;
	void change_ccd_upload_property(const char *agent, const char *item_name) const;
	void change_ccd_localmode_property(const char *agent, const QString &object_name);
	void init_ccd_localmode_property(const char *agent);
	void add_fits_keyword_string(const char *agent, const char *keyword, const QString &value) const;
	void request_file_download(const char *agent, const char *file_name) const;
	void request_file_remove(const char *agent, const char *file_name) const;
	void change_related_agent(const char *agent, const char *old_agent, const char *new_agent) const;

	void set_related_agent(const char *agent, const char *related_agent) const;
	void set_base_agent_relations() const;
	void set_related_solver_agent(const char *related_agent) const;

	// related_aget should be with trimmed service
	void set_agent_releated_agent(const char *agent, const char *related_agent, bool select) const;
	void apply_solver_source_relation();
	void change_solver_filter_property(const char *agent) const;

	void switch_solver_agent(int type);
	bool request_solver_driver(const QString &server);
	void change_server_driver(const QString &server, const char *driver, bool load) const;
	void update_solver_switch(indigo_property *property);
	void solver_switch_timeout();
	void solver_server_removed(const QString &server);
	void finish_solver_switch();
	void sync_solver_agent_menu();

	void change_agent_guider_dithering_property(const char *agent) const;
	void change_agent_imager_dithering_property(const char *agent) const;
	void change_agent_gain_property(const char *agent, QSpinBox *ccd_gain) const;
	void change_agent_offset_property(const char *agent, QSpinBox *ccd_offset) const;
	void change_agent_lens_profile_property(const char *agent, QDoubleSpinBox *guider_focal_lenght) const;
	void change_agent_binning_property(const char *agent) const;

	void change_agent_start_preview_property(const char *agent) const;
	void change_agent_start_focusing_property(const char *agent) const;
	void change_agent_star_selection(const char *agent) const;
	void change_agent_star_count(const char *agent) const;
	void change_agent_focus_params_property(const char *agent, bool set_backlash) const;
	void change_agent_focuser_bl_overshoot(const char *agent) const;
	void change_focuser_steps_property(const char *agent) const;
	void change_focuser_position_property(const char *agent) const;
	void change_focuser_focus_in_property(const char *agent) const;
	void change_focuser_focus_out_property(const char *agent) const;
	void change_focuser_subframe(const char *agent) const;
	void change_focus_estimator_property(const char *agent) const;
	void change_focuser_reverse_property(const char *agent) const;
	void change_focuser_temperature_compensation_steps(const char *agent) const;
	void clear_imager_agent_star_selection(const char *agent) const;

	void select_focuser_data(focuser_display_data show);
	void exposure_start_stop(bool clicked, bool is_sequence);

	void change_guider_agent_star_selection(const char *agent) const;
	void clear_guider_agent_star_selection(const char *agent) const;
	void change_guider_agent_star_count(const char *agent) const;
	void change_guider_agent_subframe(const char *agent) const;
	void change_agent_start_guide_property(const char *agent) const;
	void change_agent_start_calibrate_property(const char *agent) const;
	void change_detection_mode_property(const char *agent) const;
	void change_dec_guiding_property(const char *agent) const;
	void change_correction_mode_dec_property(const char *agent) const;
	void change_correction_mode_ra_property(const char *agent) const;
	void change_guider_agent_exposure(const char *agent) const;
	void change_guider_agent_callibration(const char *agent) const;
	void change_guider_agent_reverse_dec(const char *agent) const;
	void change_guider_agent_apply_dec_backlash(const char *agent) const;
	void change_guider_agent_pulse_min_max(const char *agent) const;
	void change_guider_agent_pi_aggressivity(const char *agent) const;
	void change_guider_agent_hyst_aggressivity(const char *agent) const;
	void change_guider_agent_lt_aggressivity(const char *agent) const;
	void change_guider_agent_hyst_hysteresis(const char *agent) const;
	void change_guider_agent_rswitch_aggressivity(const char *agent) const;
	void change_guider_agent_rswitch_fast_threshild(const char *agent) const;
	void change_guider_agent_ppec(const char *agent) const;
	void change_guider_agent_mkgp(const char *agent) const;
	void change_guider_agent_reset_mkgp(const char *agent) const;
	void change_guider_agent_reset_ppec(const char *agent) const;
	void change_guider_agent_i(const char *agent) const;
	void change_guider_agent_edge_clipping(const char *agent) const;
	void change_agent_ccd_preview(const char *agent, bool enable) const;

	void change_mount_agent_equatorial(const char *agent, bool sync = false) const;
	void change_mount_agent_abort(const char *agent) const;
	void change_mount_agent_location(const char *agent, QString property_prefix) const;

	void togglePolarAlignmentOverlay(bool show);
	void toggleSkyMapOverlay(bool show);
	bool isTelescopeSubTabActive(QWidget *tab) const;
	QString sky_map_server_url() const;
	void update_sky_map_server();
	void load_sky_map_catalog();
	void update_sky_map_frame();

	void change_rotator_position_property(const char *agent) const;
	void change_rotator_sync_property(const char *agent) const;
	void change_dome_azimuth_property(const char *agent) const;
	void change_dome_azimuth_sync_property(const char *agent) const;

	void change_solver_agent_hints_property(const char *agent) const;
	void clear_solver_agent_releated_agents(const char *agent) const;
	void change_solver_agent_abort(const char *agent) const;

	void disable_auto_solving(const char *agent) const;

	void update_solver_widgets_at_start(const char *image_agent, const char *solver_agent);

	void mount_agent_set_switch_async(const char *property, const char *item, bool move);

	bool get_solver_relations(char *selected_mount_agent, char* selected_solver_agent, char *selected_image_agent, char *selected_solver_source, QComboBox *solver_source_select);
	void trigger_solve_and_sync(bool recenter);
	void trigger_solve();
	void trigger_polar_alignment(bool recalculate);
	void change_solver_agent_pa_settings(const char *agent) const;

	void change_solver_goto_settings(const char *agent) const;
	void trigger_precise_goto();

	void change_scripting_agent_sequence(const char *agent, QString sequence) const;

	void select_guider_data(guider_display_data show);
	void redraw_guider_data();
	void reset_guider_data();
	void update_guider_display_mode();

	void setup_preview(const char *agent);
	bool open_image(QString file_name, int *image_size, unsigned char **image_data);

	bool show_preview_in_imager_viewer(QString &key, bool is_batch_image = false);
	bool show_preview_in_guider_viewer(QString &key);
	void show_selected_preview_in_solver_tab(QString &solver_source);
	bool save_blob_item_with_prefix(indigo_item *item, const char *prefix, char *file_name, bool auto_construct = true);
	bool save_blob_item(indigo_item *item, char *file_name);
	void save_blob_item(indigo_item *item);

	void sync_remote_files();
	void remove_synced_remote_files();

	void show_message(const char *title, const char *message, QMessageBox::Icon icon = QMessageBox::Warning) {
		QMessageBox msgBox(this);
		indigo_error(message);
		msgBox.setWindowTitle(title);
		msgBox.setIcon(icon);
		msgBox.setText(message);
		msgBox.exec();
	};
};

enum {
	CAPTURE_TAB = 0,
	SEQUENCE_TAB = 1,
	FOCUSER_TAB = 2,
	GUIDER_TAB = 3,
	TELESCOPE_TAB = 4,
	SOLVER_TAB = 5
};

#endif // IMAGERWINDOW_H
