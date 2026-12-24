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

#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <libgen.h>

#include <utils.h>
#include "imagerwindow.h"
#include "mainthread.h"
#include "qservicemodel.h"
#include "indigoclient.h"
#include "propertycache.h"
#include "qindigoservers.h"
#include "blobpreview.h"
#include "downloadname.h"
#include "logger.h"
#include "conf.h"
#include "version.h"
#include <imageviewer.h>
#include <image_stats.h>
#include <QSoundEffect>
#include <QFileInfo>
#include <QUrl>
#include <QDesktopServices>
#include <QScrollBar>
#include <QRegularExpression>
#include <QGroupBox>
#include <QGridLayout>
#include "filenametemplatedlg.h"
//#include <IndigoSequence.h>

void write_conf();

//ImageViewer *m_imager_viewer;

ImagerWindow::ImagerWindow(QWidget *parent) : QMainWindow(parent) {
	setWindowTitle(tr("Ain INDIGO Imager"));
	if (!conf.restore_window_size || conf.window_width == 0 || conf.window_height == 0) {
		adjustSize();
		resize(1200, height());
	} else {
		resize(conf.window_width, conf.window_height);
	}

	QIcon icon(":resource/appicon.png");
	setWindowIcon(icon);

	QFile f(":resource/control_panel.qss");
	f.open(QFile::ReadOnly | QFile::Text);
	QTextStream ts(&f);
	setStyleSheet(ts.readAll());
	f.close();

	mIndigoServers = new QIndigoServers(this);
	m_config_dialog = new QConfigDialog(this);
	m_add_object_dialog = new QAddCustomObject(this);

	m_sound_ok = nullptr;
	m_sound_warning = nullptr;
	m_sound_alert = nullptr;

	// Initialize reusable sound effects (parented to this so they'll be freed)
	m_sound_ok = new QSoundEffect(this);
	m_sound_ok->setSource(QUrl("qrc:/resource/ok.wav"));
	m_sound_ok->setVolume(0.5);

	m_sound_warning = new QSoundEffect(this);
	m_sound_warning->setSource(QUrl("qrc:/resource/warning.wav"));
	m_sound_warning->setVolume(0.5);

	m_sound_alert = new QSoundEffect(this);
	m_sound_alert->setSource(QUrl("qrc:/resource/error.wav"));
	m_sound_alert->setVolume(0.5);

	m_indigo_item = nullptr;
	m_guide_log = nullptr;
	m_guider_process = 0;
	m_stderr = dup(STDERR_FILENO);

	m_has_clear_focuser_selection = false;
	m_batch_running = false;
	m_has_clear_guider_selection = false;
	m_ra_correction_mode = GUIDER_CORRECTION_UNKNOWN;
	m_dec_correction_mode = GUIDER_CORRECTION_UNKNOWN;
	m_stacker = new LiveStacker();

	//  Set central widget of window
	QWidget *central = new QWidget;
	setCentralWidget(central);

	//  Set the root layout to be a VBox
	QVBoxLayout *rootLayout = new QVBoxLayout;
	rootLayout->setSpacing(0);
	rootLayout->setContentsMargins(0, 0, 0, 0);
	rootLayout->setSizeConstraint(QLayout::SetMinimumSize);
	central->setLayout(rootLayout);

	//  Create log viewer
	mLog = new QTextEdit;
	mLog->setReadOnly(true);

	on_indigo_save_log(conf.indigo_save_log);
	on_guider_save_log(conf.guider_save_log);

	// Create menubar
	QMenuBar *menu_bar = new QMenuBar;
	QMenu *menu = new QMenu("&File");
	QMenu *sub_menu;
	QAction *act;

	act = menu->addAction(tr("&Manage Services"));
	connect(act, &QAction::triggered, this, &ImagerWindow::on_servers_act);

	act = menu->addAction("Manage Service &Configurations");
	connect(act, &QAction::triggered, this, &ImagerWindow::on_service_config_act);

	act = menu->addAction("&INDIGO Control Panel");
	connect(act, &QAction::triggered, this, &ImagerWindow::on_start_control_panel_act);
	is_control_panel_running = false;

	menu->addSeparator();

	act = menu->addAction(tr("&Save Image As..."));
	connect(act, &QAction::triggered, this, &ImagerWindow::on_image_save_act);

	menu->addSeparator();

	act = menu->addAction(tr("Image Output &Settings..."));
	connect(act, &QAction::triggered, this, &ImagerWindow::on_output_settings_act);

	menu->addSeparator();

	act = menu->addAction(tr("&Load Device ACL..."));
	connect(act, &QAction::triggered, this, &ImagerWindow::on_acl_load_act);

	act = menu->addAction(tr("&Append to Device ACL..."));
	connect(act, &QAction::triggered, this, &ImagerWindow::on_acl_append_act);

	act = menu->addAction(tr("&Save Device ACL As..."));
	connect(act, &QAction::triggered, this, &ImagerWindow::on_acl_save_act);

	act = menu->addAction(tr("&Clear Device ACL"));
	connect(act, &QAction::triggered, this, &ImagerWindow::on_acl_clear_act);

	menu->addSeparator();

	act = menu->addAction(tr("&Exit"));
	connect(act, &QAction::triggered, this, &ImagerWindow::on_exit_act);

	menu_bar->addMenu(menu);

	menu = new QMenu("&Edit");
	act = menu->addAction(tr("Clear &Messages"));
	connect(act, &QAction::triggered, mLog, &QTextEdit::clear);
	menu_bar->addMenu(menu);

	menu = new QMenu("&Settings");

	act = menu->addAction(tr("Save &noname images"));
	act->setCheckable(true);
	act->setChecked(conf.save_noname_images);
	connect(act, &QAction::toggled, this, &ImagerWindow::on_save_noname_images_changed);

	sub_menu = menu->addMenu("&Preview Mode");

	QActionGroup *preview_mode_group = new QActionGroup(this);
	preview_mode_group->setExclusive(true);

	act = sub_menu->addAction("&Off (Use actual images)");
	act->setCheckable(true);
	if (conf.preview_mode == NO_PREVIEWS) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_preview_mode_off);
	preview_mode_group->addAction(act);

	sub_menu->addSeparator();

	act = sub_menu->addAction("Guider preview: &Fine");
	act->setCheckable(true);
	if (conf.preview_mode == GUIDER_FINE_PREVIEW) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_preview_mode_fine_guider);
	preview_mode_group->addAction(act);

	act = sub_menu->addAction("Guider preview: &Normal");
	act->setCheckable(true);
	if (conf.preview_mode == GUIDER_NORMAL_PREVIEW) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_preview_mode_normal_guider);
	preview_mode_group->addAction(act);

	act = sub_menu->addAction("Guider preview: &Coarse");
	act->setCheckable(true);
	if (conf.preview_mode == GUIDER_COARSE_PREVIEW) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_preview_mode_coarse_guider);
	preview_mode_group->addAction(act);

	sub_menu->addSeparator();

	act = sub_menu->addAction("Imager && Guider previews: &Fine");
	act->setCheckable(true);
	if (conf.preview_mode == ALL_FINE_PREVIEWS) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_preview_mode_fine_all);
	preview_mode_group->addAction(act);

	act = sub_menu->addAction("Imager && Guider previews: &Normal");
	act->setCheckable(true);
	if (conf.preview_mode == ALL_NORMAL_PREVIEWS) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_preview_mode_normal_all);
	preview_mode_group->addAction(act);

	act = sub_menu->addAction("Imager && Guider previews: &Coarse");
	act->setCheckable(true);
	if (conf.preview_mode == ALL_COARSE_PREVIEWS) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_preview_mode_coarse_all);
	preview_mode_group->addAction(act);

	menu->addSeparator();

	sub_menu = menu->addMenu("Plate &Solver Agent");
	sub_menu->setToolTipsVisible(true);

	QActionGroup *solver_agent_group = new QActionGroup(this);
	solver_agent_group->setExclusive(true);

	m_solver_astrometry_act = sub_menu->addAction("&Astrometry");
	m_solver_astrometry_act->setCheckable(true);
	connect(m_solver_astrometry_act, &QAction::triggered, this, &ImagerWindow::on_solver_agent_astrometry);
	solver_agent_group->addAction(m_solver_astrometry_act);

	m_solver_platesolver_act = sub_menu->addAction("&INDIGO Solver");
	m_solver_platesolver_act->setCheckable(true);
	m_solver_platesolver_act->setToolTip("Needs its indexes installed and selected: Platesolver Agent > Index management in INDIGO Control Panel");
	connect(m_solver_platesolver_act, &QAction::triggered, this, &ImagerWindow::on_solver_agent_platesolver);
	solver_agent_group->addAction(m_solver_platesolver_act);

	m_solver_switch_target = conf.solver_agent_type;
	sync_solver_agent_menu();
	m_solver_switch_timer = new QTimer(this);
	m_solver_switch_timer->setSingleShot(true);
	m_solver_switch_timer->setInterval(15000);
	connect(m_solver_switch_timer, &QTimer::timeout, this, &ImagerWindow::solver_switch_timeout);

	act = menu->addAction(tr("Load Sc&heduler Agent"));
	act->setCheckable(true);
	act->setChecked(conf.scheduler_enabled);
	act->setToolTip(tr("Load the Scheduler Agent on the connected servers and on each server when it connects;\nthe Scheduler tab is shown while the agent is loaded, turning this off does not unload it"));
	connect(act, &QAction::toggled, this, &ImagerWindow::on_scheduler_enabled_changed);

	/*
	act = menu->addAction(tr("Enable &BLOBs"));
	act->setCheckable(true);
	act->setChecked(conf.blobs_enabled);
	connect(act, &QAction::toggled, this, &ImagerWindow::on_blobs_changed);
	*/

	menu->addSeparator();

	act = menu->addAction(tr("&Auto connect new services"));
	act->setCheckable(true);
	act->setChecked(conf.auto_connect);
	connect(act, &QAction::toggled, this, &ImagerWindow::on_bonjour_changed);

	act = menu->addAction(tr("&Restore window size at start"));
	act->setCheckable(true);
	act->setChecked(conf.restore_window_size);
	connect(act, &QAction::toggled, this, &ImagerWindow::on_restore_window_size_changed);

	act = menu->addAction(tr("&Compact window layout"));
	act->setCheckable(true);
	act->setChecked(conf.compact_window_layout);
	connect(act, &QAction::toggled, this, &ImagerWindow::on_compact_window_layout_changed);

	act = menu->addAction(tr("Require user &confirmation"));
	act->setCheckable(true);
	act->setChecked(conf.require_confirmation);
	connect(act, &QAction::toggled, this, &ImagerWindow::on_require_confirmtion);

	act = menu->addAction(tr("&Use host suffix"));
	act->setCheckable(true);
	act->setChecked(conf.indigo_use_host_suffix);
	connect(act, &QAction::toggled, this, &ImagerWindow::on_use_suffix_changed);

	act = menu->addAction(tr("Use &locale specific decimal separator"));
	act->setCheckable(true);
	act->setChecked(conf.use_system_locale);
	connect(act, &QAction::toggled, this, &ImagerWindow::on_use_system_locale_changed);

	menu->addSeparator();

	QActionGroup *sound_group = new QActionGroup(this);
	sound_group->setExclusive(true);

	act = menu->addAction("No sounds");
	act->setCheckable(true);
	if (conf.sound_notification_level == AIN_NO_SOUND) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_sound_notifications_nosound);
	sound_group->addAction(act);

	act = menu->addAction("Play Alert && Warning sounds");
	act->setCheckable(true);
	if (conf.sound_notification_level == AIN_WARNING_SOUND) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_sound_notifications_warning);
	sound_group->addAction(act);

	act = menu->addAction("Play all sounds");
	act->setCheckable(true);
	if (conf.sound_notification_level == AIN_OK_SOUND) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_sound_notifications_all);
	sound_group->addAction(act);

	menu->addSeparator();

	act = menu->addAction(tr("Enable image &antialiasing"));
	act->setCheckable(true);
	act->setChecked(conf.antialiasing_enabled);
	connect(act, &QAction::toggled, this, &ImagerWindow::on_antialias_view);

	act = menu->addAction(tr("Enable guider &antialiasing"));
	act->setCheckable(true);
	act->setChecked(conf.guider_antialiasing_enabled);
	connect(act, &QAction::toggled, this, &ImagerWindow::on_antialias_guide_view);

	menu->addSeparator();

	sub_menu = menu->addMenu("&Guider Graph");

	QActionGroup *graph_group = new QActionGroup(this);
	graph_group->setExclusive(true);

	act = sub_menu->addAction("&RA / Dec Drift (pixels)");
	act->setCheckable(true);
	if (conf.guider_display == SHOW_RA_DEC_DRIFT) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_guide_show_rd_drift);
	graph_group->addAction(act);

	act = sub_menu->addAction("RA / &Dec Drift (arcsec)");
	act->setCheckable(true);
	if (conf.guider_display == SHOW_RA_DEC_S_DRIFT) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_guide_show_rd_s_drift);
	graph_group->addAction(act);

	act = sub_menu->addAction("RA / Dec &Pulses (sec)");
	act->setCheckable(true);
	if (conf.guider_display == SHOW_RA_DEC_PULSE) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_guide_show_rd_pulse);
	graph_group->addAction(act);

	act = sub_menu->addAction("&X / Y Drift (pixels)");
	act->setCheckable(true);
	if (conf.guider_display == SHOW_X_Y_DRIFT) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_guide_show_xy_drift);
	graph_group->addAction(act);

	sub_menu = menu->addMenu("Guider &RMSE Averaging");

	QActionGroup *rmse_group = new QActionGroup(this);
	rmse_group->setExclusive(true);

	act = sub_menu->addAction("&Since Guiding Started");
	act->setCheckable(true);
	if (conf.guider_rmse_display == SHOW_RMSE_SESSION) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_guide_rmse_session);
	rmse_group->addAction(act);

	act = sub_menu->addAction("&Short Term, Recent Frames Only");
	act->setCheckable(true);
	if (conf.guider_rmse_display == SHOW_RMSE_SHORT_TERM) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_guide_rmse_short_term);
	rmse_group->addAction(act);

	menu->addSeparator();

	act = menu->addAction(tr("&Save Guiding Log"));
	act->setCheckable(true);
	act->setChecked(conf.guider_save_log);
	connect(act, &QAction::toggled, this, &ImagerWindow::on_guider_save_log);

	act = menu->addAction(tr("Save &INDGO Log"));
	act->setCheckable(true);
	act->setChecked(conf.indigo_save_log);
	connect(act, &QAction::toggled, this, &ImagerWindow::on_indigo_save_log);

	menu->addSeparator();

	QActionGroup *log_group = new QActionGroup(this);
	log_group->setExclusive(true);

	act = menu->addAction("Log &Error");
	act->setCheckable(true);
	if (conf.indigo_log_level == INDIGO_LOG_ERROR) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_log_error);
	log_group->addAction(act);

	act = menu->addAction("Log &Info");
	act->setCheckable(true);
	if (conf.indigo_log_level == INDIGO_LOG_INFO) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_log_info);
	log_group->addAction(act);

	act = menu->addAction("Log &Debug");
	act->setCheckable(true);
	if (conf.indigo_log_level == INDIGO_LOG_DEBUG) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_log_debug);
	log_group->addAction(act);

	act = menu->addAction("Log &Trace");
	act->setCheckable(true);
	if (conf.indigo_log_level == INDIGO_LOG_TRACE) act->setChecked(true);
	connect(act, &QAction::triggered, this, &ImagerWindow::on_log_trace);
	log_group->addAction(act);

	menu_bar->addMenu(menu);

	QMenu *tools_menu = new QMenu("&Tools");
	QAction *tools_act;

	tools_act = tools_menu->addAction(tr("Image &statistics"));
	tools_act->setCheckable(true);
	tools_act->setChecked(conf.statistics_enabled);
	connect(tools_act, &QAction::toggled, this, &ImagerWindow::on_statistics_show);

	tools_act = tools_menu->addAction(tr("Image &center"));
	tools_act->setCheckable(true);
	tools_act->setChecked(conf.imager_show_reference);
	connect(tools_act, &QAction::toggled, this, &ImagerWindow::on_imager_show_reference);

	// Image Inspector action toggles inspection overlay in the image viewer
	tools_act = tools_menu->addAction(tr("Image &Inspector"));
	tools_act->setCheckable(true);
	connect(tools_act, &QAction::toggled, this, [this](bool checked){
		if (!m_imager_viewer) return;
		if (checked) {
			m_imager_viewer->runImageInspection();
			m_imager_viewer->showInspectionOverlay(true);
		} else {
			m_imager_viewer->showInspectionOverlay(false);
		}
	});

	tools_menu->addSeparator();

	tools_act = tools_menu->addAction(tr("Live image S&tack"));
	tools_act->setCheckable(true);
	tools_act->setChecked(conf.live_stacking_enabled);
	connect(tools_act, &QAction::toggled, this, &ImagerWindow::on_live_stack_changed);

	tools_act = tools_menu->addAction(tr("&Reset live stack"));
	connect(tools_act, &QAction::triggered, this, &ImagerWindow::on_live_stack_reset);

	menu_bar->addMenu(tools_menu);

	menu = new QMenu("&Help");

	act = menu->addAction(tr("Online &User Guide"));
	connect(act, &QAction::triggered, this, &ImagerWindow::on_user_guide_act);
	menu_bar->addMenu(menu);

	menu->addSeparator();

	act = menu->addAction(tr("&About"));
	connect(act, &QAction::triggered, this, &ImagerWindow::on_about_act);
	menu_bar->addMenu(menu);

	rootLayout->addWidget(menu_bar);

	// Create properties viewing area
	QWidget *view = new QWidget;
	m_property_layout = new QVBoxLayout;
	m_property_layout->setSpacing(2);
	m_property_layout->setContentsMargins(5, 5, 5, 5);
	m_property_layout->setSizeConstraint(QLayout::SetMinimumSize);
	view->setLayout(m_property_layout);
	rootLayout->addWidget(view);

	QWidget *form_panel = new QWidget();
	m_form_layout = new QVBoxLayout();
	m_form_layout->setSpacing(2);
	m_form_layout->setContentsMargins(1, 0, 0, 0);
	form_panel->setLayout(m_form_layout);

	// Tools Panel
	QWidget *tools_panel = new QWidget;
	QVBoxLayout *tools_panel_layout = new QVBoxLayout();
	tools_panel_layout->setSpacing(0);
	tools_panel_layout->setContentsMargins(0, 0, 1, 0);
	tools_panel->setLayout(tools_panel_layout);

	// Tools tabbar
	m_tools_tabbar = new QTabWidget;
	tools_panel_layout->addWidget(m_tools_tabbar);

	QFrame *capture_frame = new QFrame();
	m_tools_tabbar->addTab(capture_frame, "&Capture");
	create_imager_tab(capture_frame);

	QFrame *sequence_frame = new QFrame;
	m_tools_tabbar->addTab(sequence_frame,  "Se&quence");
	create_sequence_tab(sequence_frame);

	QFrame *scheduler_frame = new QFrame;
	m_tools_tabbar->addTab(scheduler_frame,  "Sc&heduler");
	create_scheduler_tab(scheduler_frame);
	update_scheduler_tab();

	QFrame *focuser_frame = new QFrame;
	m_tools_tabbar->addTab(focuser_frame, "F&ocus");
	create_focuser_tab(focuser_frame);
	//m_tools_tabbar->setTabEnabled(1, false);

	QFrame *guider_frame = new QFrame;
	m_tools_tabbar->addTab(guider_frame, "&Guide");
	create_guider_tab(guider_frame);

	QFrame *telescope_frame = new QFrame;
	m_tools_tabbar->addTab(telescope_frame, "&Telescope");
	create_telescope_tab(telescope_frame);

	QFrame *solver_frame = new QFrame;
	m_tools_tabbar->addTab(solver_frame, "Sol&ver");
	create_solver_tab(solver_frame);

	/*
	QFrame *sequence_frame = new QFrame;
	tools_tabbar->addTab(sequence_frame, "&Sequence");
	//create_telescope_tab(sequence_frame);
	*/

	connect(m_tools_tabbar, &QTabWidget::currentChanged, this, &ImagerWindow::on_tab_changed);

	// Image viewer
	m_imager_viewer = new ImageViewer(this);
	m_imager_viewer->setText("No Image");
	m_imager_viewer->setToolTip("No Image");
	m_imager_viewer->setToolBarMode(ImageViewer::ToolBarMode::Visible);
	m_form_layout->addWidget((QWidget*)m_imager_viewer, 85);
	m_imager_viewer->setObjectName("ImagerViewer");
	m_imager_viewer->setMinimumWidth(IMAGE_AREA_MIN_WIDTH);
	m_imager_viewer->setStretch(conf.preview_stretch_level);
	m_imager_viewer->setDebayer(conf.preview_bayer_pattern);
	m_imager_viewer->setBalance(conf.preview_color_balance);
	m_imager_viewer->enableSNRMode(true);  // Enable SNR mode for capture tab
	m_imager_viewer->showStackButton(conf.live_stacking_enabled);
	m_visible_viewer = m_imager_viewer;

	// Image guide viewer
	m_guider_viewer = new ImageViewer(this, false, false);
	m_guider_viewer->setObjectName("GuiderViewer");
	m_guider_viewer->setText("Guider Image");
	m_guider_viewer->setToolBarMode(ImageViewer::ToolBarMode::Visible);
	m_guider_viewer->setStretch(conf.guider_stretch_level);
	m_guider_viewer->setDebayer(BAYER_PAT_AUTO);
	m_guider_viewer->setBalance(conf.guider_color_balance);
	m_guider_viewer->enableSNRMode(true);  // Enable SNR mode for guider tab
	m_guider_viewer->setVisible(false);

	m_sequence_editor2 = new IndigoSequence();
	m_sequence_editor2->setObjectName("SequenceEditor");

	QSplitter* hSplitter = new QSplitter;
	hSplitter->addWidget(tools_panel);
	hSplitter->addWidget(form_panel);
	hSplitter->setStretchFactor(0, 10);
	hSplitter->setStretchFactor(1, 90);

	m_property_layout->addWidget(hSplitter, 85);

	// Log viewer
	if (conf.compact_window_layout) {
		m_form_layout->addWidget(mLog, 15);
	} else {
		m_property_layout->addWidget(mLog, 15);
	}

	// Load sequencer code from resource
	load_sequencer_code();
	// indigo_error("%s", m_sequencer_code.toUtf8().data());

	//  Start up the client
	IndigoClient::instance().enable_blobs(conf.blobs_enabled);
	IndigoClient::instance().start("INDIGO Imager");

	mServiceModel = &QServiceModel::instance();
	indigo_debug("servicemodel %p", mServiceModel);
	mServiceModel->enable_auto_connect(conf.auto_connect);

	connect(m_imager_viewer, &ImageViewer::stretchChanged,   this, &ImagerWindow::on_imager_stretch_changed);
	connect(m_imager_viewer, &ImageViewer::debayerChanged,   this, &ImagerWindow::on_imager_debayer_changed);
	connect(m_imager_viewer, &ImageViewer::BalanceChanged,   this, &ImagerWindow::on_imager_cb_changed);
	connect(m_imager_viewer, &ImageViewer::showStackChanged, this, [this](bool showing_stack) {
		if (showing_stack) {
			on_stack_updated();
		} else {
			preview_image *image = preview_cache.get(m_image_key);
			if (image) {
				m_imager_viewer->setImage(*image);
				ImageStats stats;
				if (conf.statistics_enabled)
					stats = imageStats((const uint8_t*)image->m_raw_data, image->m_width, image->m_height, image->m_pix_format);
				m_imager_viewer->setImageStats(stats);
			}
		}
	});
	connect(m_guider_viewer, &ImageViewer::stretchChanged, this, &ImagerWindow::on_guider_stretch_changed);
	connect(m_guider_viewer, &ImageViewer::BalanceChanged, this, &ImagerWindow::on_guider_cb_changed);

	connect(this, &ImagerWindow::move_resize_focuser_selection, m_imager_viewer, &ImageViewer::moveResizeSelection);
	connect(this, &ImagerWindow::move_resize_focuser_extra_selection, m_imager_viewer, &ImageViewer::moveResizeExtraSelection);
	connect(this, &ImagerWindow::show_focuser_extra_selection, m_imager_viewer, &ImageViewer::showExtraSelection);
	connect(this, &ImagerWindow::show_focuser_selection, m_imager_viewer, &ImageViewer::showSelection);
	connect(this, &ImagerWindow::move_resize_guider_selection, m_guider_viewer, &ImageViewer::moveResizeSelection);
	connect(this, &ImagerWindow::move_resize_guider_extra_selection, m_guider_viewer, &ImageViewer::moveResizeExtraSelection);
	connect(this, &ImagerWindow::show_guider_extra_selection, m_guider_viewer, &ImageViewer::showExtraSelection);
	connect(this, &ImagerWindow::show_guider_selection, m_guider_viewer, &ImageViewer::showSelection);
	connect(this, &ImagerWindow::move_guider_reference, m_guider_viewer, &ImageViewer::moveReference);
	connect(this, &ImagerWindow::show_guider_reference, m_guider_viewer, &ImageViewer::showReference);
	connect(this, &ImagerWindow::resize_guider_edge_clipping, m_guider_viewer, &ImageViewer::resizeEdgeClipping);
	connect(this, &ImagerWindow::show_guider_edge_clipping, m_guider_viewer, &ImageViewer::showEdgeClipping);

	connect(this, &ImagerWindow::set_combobox_current_text, this, &ImagerWindow::on_set_combobox_current_text);
	connect(this, &ImagerWindow::set_combobox_current_index, this, &ImagerWindow::on_set_combobox_current_index);
	connect(this, &ImagerWindow::add_combobox_item, this, &ImagerWindow::on_add_combobox_item);
	connect(this, &ImagerWindow::remove_combobox_item, this, &ImagerWindow::on_remove_combobox_item);
	connect(this, &ImagerWindow::clear_combobox, this, &ImagerWindow::on_clear_combobox);

	connect(this, &ImagerWindow::set_enabled, this, &ImagerWindow::on_set_enabled);
	connect(this, &ImagerWindow::set_widget_state, this, &ImagerWindow::on_set_widget_state);
	connect(this, &ImagerWindow::set_guider_label, this, &ImagerWindow::on_set_guider_label);
	connect(this, &ImagerWindow::set_lcd, this, &ImagerWindow::on_set_lcd);
	connect(this, &ImagerWindow::set_lineedit_text, this, &ImagerWindow::on_set_lineedit_text);
	connect(this, QOverload<QDoubleSpinBox*, double>::of(&ImagerWindow::set_spinbox_value), this, QOverload<QDoubleSpinBox*, double>::of(&ImagerWindow::on_set_spinbox_value));
	connect(this, QOverload<QSpinBox*, double>::of(&ImagerWindow::set_spinbox_value), this, QOverload<QSpinBox*, double>::of(&ImagerWindow::on_set_spinbox_value));
	connect(this, QOverload<QDoubleSpinBox*, indigo_item*, int>::of(&ImagerWindow::configure_spinbox), this, QOverload<QDoubleSpinBox*, indigo_item*, int>::of(&ImagerWindow::on_configure_spinbox));
	connect(this, QOverload<QSpinBox*, indigo_item*, int>::of(&ImagerWindow::configure_spinbox), this, QOverload<QSpinBox*, indigo_item*, int>::of(&ImagerWindow::on_configure_spinbox));
	connect(this, QOverload<QLabel*, QString>::of(&ImagerWindow::set_text), this, QOverload<QLabel*, QString>::of(&ImagerWindow::on_set_text));
	connect(this, QOverload<QLineEdit*, QString>::of(&ImagerWindow::set_text), this, QOverload<QLineEdit*, QString>::of(&ImagerWindow::on_set_text));
	connect(this, QOverload<QPushButton*, QString>::of(&ImagerWindow::set_text), this, QOverload<QPushButton*, QString>::of(&ImagerWindow::on_set_text));
	connect(this, QOverload<QCheckBox*, QString>::of(&ImagerWindow::set_text), this, QOverload<QCheckBox*, QString>::of(&ImagerWindow::on_set_text));

	connect(this, &ImagerWindow::set_rotator_position, this, &ImagerWindow::on_set_rotator_position);
	connect(this, &ImagerWindow::set_rotator_target, this, &ImagerWindow::on_set_rotator_target);
	connect(this, &ImagerWindow::set_rotator_target_visible, this, &ImagerWindow::on_set_rotator_target_visible);
	connect(this, &ImagerWindow::set_rotator_pick_enabled, this, &ImagerWindow::on_set_rotator_pick_enabled);
	connect(this, &ImagerWindow::set_rotator_limits, this, &ImagerWindow::on_set_rotator_limits);
	connect(this, &ImagerWindow::set_rotator_reversed, this, &ImagerWindow::on_set_rotator_reversed);

	connect(this, &ImagerWindow::set_dome_type, this, &ImagerWindow::on_set_dome_type);
	connect(this, &ImagerWindow::set_dome_dimensions, this, &ImagerWindow::on_set_dome_dimensions);
	connect(this, &ImagerWindow::set_dome_azimuth, this, &ImagerWindow::on_set_dome_azimuth);
	connect(this, &ImagerWindow::set_dome_shutter, this, &ImagerWindow::on_set_dome_shutter);
	connect(this, &ImagerWindow::set_dome_telescope, this, &ImagerWindow::on_set_dome_telescope);
	connect(this, &ImagerWindow::set_dome_side_of_pier, this, &ImagerWindow::on_set_dome_side_of_pier);
	connect(this, &ImagerWindow::set_dome_latitude, this, &ImagerWindow::on_set_dome_latitude);
	connect(this, &ImagerWindow::set_dome_optics, this, &ImagerWindow::on_set_dome_optics);

	connect(this, &ImagerWindow::show_widget, this, &ImagerWindow::on_show);
	connect(this, &ImagerWindow::set_tooltip, this, &ImagerWindow::on_set_tooltip);
	connect(this, &ImagerWindow::set_special_value_text, this, &ImagerWindow::on_set_special_value_text);
	connect(this, &ImagerWindow::set_button_icon, this, &ImagerWindow::on_set_button_icon);
	connect(this, &ImagerWindow::configure_corr_response, this, &ImagerWindow::on_configure_corr_response);
	connect(this, &ImagerWindow::set_checkbox_checked, this, &ImagerWindow::on_set_checkbox_checked);
	connect(this, &ImagerWindow::set_checkbox_state, this, &ImagerWindow::on_set_checkbox_state);

	connect(mServiceModel, &QServiceModel::serviceAdded, mIndigoServers, &QIndigoServers::onAddService);
	connect(mServiceModel, &QServiceModel::serviceRemoved, mIndigoServers, &QIndigoServers::onRemoveService);
	connect(mServiceModel, &QServiceModel::serviceConnectionChange, mIndigoServers, &QIndigoServers::onConnectionChange);

	connect(mIndigoServers, &QIndigoServers::requestConnect, mServiceModel, &QServiceModel::onRequestConnect);
	connect(mIndigoServers, &QIndigoServers::requestDisconnect, mServiceModel, &QServiceModel::onRequestDisconnect);
	connect(mIndigoServers, &QIndigoServers::requestAddManualService, mServiceModel, &QServiceModel::onRequestAddManualService);
	connect(mIndigoServers, &QIndigoServers::requestRemoveManualService, mServiceModel, &QServiceModel::onRequestRemoveManualService);
	connect(mIndigoServers, &QIndigoServers::requestSaveServices, mServiceModel, &QServiceModel::onRequestSaveServices);

	connect(m_add_object_dialog, &QAddCustomObject::requestAddCustomObject, this, &ImagerWindow::on_custom_object_added);

	connect(m_config_dialog, &QConfigDialog::requestSaveConfig, this, &ImagerWindow::on_save_config);
	connect(m_config_dialog, &QConfigDialog::requestLoadConfig, this, &ImagerWindow::on_load_config);
	connect(m_config_dialog, &QConfigDialog::requestRemoveConfig, this, &ImagerWindow::on_delete_config);
	connect(m_config_dialog, &QConfigDialog::agentChanged, this, &ImagerWindow::on_config_agent_changed);

	// NOTE: logging should be before update and delete of properties as they release the copy!!!
	connect(&IndigoClient::instance(), &IndigoClient::property_defined, this, &ImagerWindow::on_message_sent);
	connect(&IndigoClient::instance(), &IndigoClient::property_changed, this, &ImagerWindow::on_message_sent);
	connect(&IndigoClient::instance(), &IndigoClient::property_deleted, this, &ImagerWindow::on_message_sent);
	connect(&IndigoClient::instance(), &IndigoClient::message_received_v2, this, &ImagerWindow::on_message_sent);
	connect(&IndigoClient::instance(), &IndigoClient::message_received_v3, this, &ImagerWindow::on_message_received);

	connect(
		&IndigoClient::instance(),
		&IndigoClient::imager_download_started,
		this,
		[this]() {
			// Snapshot names at download-start so they can't be changed mid-download.
			m_fn_ctx.object_name = m_remote_object_name.trimmed();
			// use snapshot of fn_ctx to ensure values don't change mid-download.
			m_fn_ctx_snapshot = m_fn_ctx;
			m_download_label->setMovie(m_download_spinner);
			m_download_spinner->start();
		}
	);

	connect(
		&IndigoClient::instance(),
		&IndigoClient::imager_download_completed,
		this,
		[this]() {
			m_download_spinner->stop();
			m_download_label->clear();
		}
	);

	connect(&IndigoClient::instance(), &IndigoClient::property_defined, this, &ImagerWindow::on_property_define, Qt::BlockingQueuedConnection);
	connect(&IndigoClient::instance(), &IndigoClient::property_changed, this, &ImagerWindow::on_property_change, Qt::BlockingQueuedConnection);
	connect(&IndigoClient::instance(), &IndigoClient::property_deleted, this, &ImagerWindow::on_property_delete, Qt::QueuedConnection);

	// in some cases Qt::BlockingQueuedConnection causes app to hang, use of Qt::QueuedConnection is safe as blob is cached
	connect(&IndigoClient::instance(), &IndigoClient::create_preview, this, &ImagerWindow::on_create_preview, Qt::QueuedConnection);
	//connect(&IndigoClient::instance(), &IndigoClient::obsolete_preview, this, &ImagerWindow::on_obsolete_preview, Qt::BlockingQueuedConnection);
	connect(&IndigoClient::instance(), &IndigoClient::remove_preview, this, &ImagerWindow::on_remove_preview, Qt::QueuedConnection);

	connect(&Logger::instance(), &Logger::do_log, this, &ImagerWindow::on_window_log);

	connect(m_imager_viewer, &ImageViewer::mouseRightPress, this, &ImagerWindow::on_image_right_click);
	connect(m_imager_viewer, &ImageViewer::mouseRightPressRADec, this, &ImagerWindow::on_image_right_click_ra_dec);
	connect(m_guider_viewer, &ImageViewer::mouseRightPress, this, &ImagerWindow::on_guider_image_right_click);

	//connect(m_sequence_editor, &SequenceEditor::sequence_updated, this, &ImagerWindow::on_sequence_updated);
	connect(m_sequence_editor2, &IndigoSequence::requestSequence, this, &ImagerWindow::on_request_sequence);

	connect(m_add_object_dialog, &QAddCustomObject::requestPopulate, this, &ImagerWindow::on_custom_object_populate);

	select_focuser_data(conf.focuser_display);
	select_guider_data(conf.guider_display);
	update_guider_display_mode();
	m_imager_viewer->enableAntialiasing(conf.antialiasing_enabled);
	m_imager_viewer->showReference(conf.imager_show_reference);
	m_guider_viewer->enableAntialiasing(conf.guider_antialiasing_enabled);

	// Create and setup the polar alignment widget
	m_polarAlignWidget = new PolarAlignmentWidget(m_imager_viewer);
	m_polarAlignWidget->setStyleSheet("background-color: rgba(0, 0, 0, 120);"); // Semi-transparent background
	m_polarAlignWidget->setVisible(false);


	connect(m_imager_viewer, &ImageViewer::viewerResized, this, [this]() {
		if (m_polarAlignWidget && m_polarAlignWidget->isVisible())
			togglePolarAlignmentOverlay(true);
	});
	connect(m_imager_viewer, &ImageViewer::viewerShown, this, [this]() {
		if (m_polarAlignWidget && m_polarAlignWidget->isVisible())
			togglePolarAlignmentOverlay(true);
	});

	// load manually configured services
	mServiceModel->loadManualServices();

	m_custom_object_model = new CustomObjectModel();
	m_custom_object_model->loadObjects();
}

// how long the exit waits for the INDIGO client to stop and then for the workers to end, in ms
#define SHUTDOWN_TIMEOUT 5000

ImagerWindow::~ImagerWindow () {
	indigo_debug("CALLED: %s\n", __FUNCTION__);
	QSize wsize = size();
	conf.window_width = wsize.width();
	conf.window_height = wsize.height();
	write_conf();
	// the workers that wait for a property give up
	ain_exiting() = true;
	// nothing of the client reaches the window any more, a thread of the client blocked on a signal to it goes on
	QObject::disconnect(&IndigoClient::instance(), nullptr, this, nullptr);
	QObject::disconnect(&Logger::instance(), nullptr, this, nullptr);
	QFuture<void> stopped = QtConcurrent::run([]() {
		IndigoClient::instance().stop();
	});
	if (!wait_dropping_calls(this, [&stopped]() { return stopped.isFinished(); }, SHUTDOWN_TIMEOUT)) {
		indigo_error("AIN: the INDIGO client does not stop, exiting without it");
	}
	// the workers use the window, it is taken apart after they end
	if (!wait_dropping_calls(this, []() { return QThreadPool::globalInstance()->activeThreadCount() == 0; }, SHUTDOWN_TIMEOUT)) {
		indigo_error("AIN: %d workers still run, exiting without them", QThreadPool::globalInstance()->activeThreadCount());
	}
	preview_cache.clear_all();
	// Stop and detach the download spinner movie explicitly.
	if (m_download_label) {
		m_download_label->setMovie(nullptr);
	}
	if (m_download_spinner) {
		m_download_spinner->stop();
		delete m_download_spinner;
		m_download_spinner = nullptr;
	}
	delete m_imager_viewer;
	delete m_stacker;
	if (m_indigo_item) {
		if (m_indigo_item->blob.value) {
			free(m_indigo_item->blob.value);
		}
		free(m_indigo_item);
		m_indigo_item = nullptr;
	}
	delete mLog;
	delete mIndigoServers;
	delete m_config_dialog;
	delete mServiceModel;
	delete m_custom_object_model;
	delete m_add_object_dialog;
}

void ImagerWindow::load_sequencer_code() {
	QFile sf(":/scripts/Sequencer.js");
	if (!sf.open(QFile::ReadOnly | QFile::Text)) {
		indigo_error("Can't open sequencer script resource '%s'!", sf.fileName().toUtf8().data());
		return;
	}
	QTextStream ss(&sf);
	m_sequencer_code = ss.readAll();
	sf.close();
}

void ImagerWindow::window_log(const char *message, int state) {
	char timestamp[255];
	char log_line[512];

	if (!message || !mLog) return;

	get_time(timestamp);

	QString msg(message);
	switch (state) {
	case INDIGO_ALERT_STATE:
		mLog->setTextColor(LOG_ALERT_TEXT);
		play_sound(AIN_ALERT_SOUND);
		break;
	case INDIGO_BUSY_STATE:
		mLog->setTextColor(LOG_BUSY_TEXT);
		if (msg.contains("warn", Qt::CaseInsensitive)) {
			play_sound(AIN_WARNING_SOUND);
		}
		break;
	default: {
			if (
				(
					msg.contains("fail", Qt::CaseInsensitive)
				) || ( /* match "error" but not polar alignment error messages */
					msg.contains("error", Qt::CaseInsensitive) &&
					!msg.contains("Polar error:") &&
					!msg.contains("adjustment knob", Qt::CaseInsensitive)
				)
			) {
				mLog->setTextColor(LOG_ALERT_TEXT);
				play_sound(AIN_ALERT_SOUND);
			} else if (msg.contains("warn", Qt::CaseInsensitive)) {
				mLog->setTextColor(LOG_BUSY_TEXT);
				play_sound(AIN_WARNING_SOUND);
			} else {
				if (
					msg.contains("finish", Qt::CaseInsensitive) ||
					msg.contains("complete", Qt::CaseInsensitive)
				) {
					play_sound(AIN_OK_SOUND);
				}
				mLog->setTextColor(Qt::white);
			}
			break;
		}
	}
	snprintf(log_line, 512, "%s %s", timestamp, message);
	indigo_log("[message] %s\n", log_line);
	mLog->append(log_line);
	mLog->verticalScrollBar()->setValue(mLog->verticalScrollBar()->maximum());
}

bool ImagerWindow::show_preview_in_imager_viewer(QString &key, bool is_batch_image) {
	preview_image *image = preview_cache.get(key);
	if (image) {
		const bool should_stack = conf.live_stacking_enabled && (m_batch_running || is_batch_image);
		// JPEG/TIFF images have no raw data and cannot be stacked; show them
		// directly and reset any stale stack so it isn't displayed afterwards.
		if (should_stack && image->m_raw_data == nullptr) {
			m_stacker->resetStack();
			m_imager_viewer->setStackableIndicator(false);
			m_imager_viewer->setImage(*image);
			m_imager_viewer->setImageStats(ImageStats{});
		} else if (should_stack) {
			m_imager_viewer->setStackableIndicator(true);
			const bool align_live_stack = (m_fn_ctx.frame_type.compare("Light", Qt::CaseInsensitive) == 0);
			m_stacker->addImage(image, align_live_stack);
			if (m_imager_viewer->isShowingStack()) {
				on_stack_updated();
			} else {
				m_imager_viewer->setImage(*image);
			}
		} else {
			m_imager_viewer->setImage(*image);
		}
		m_imager_viewer->centerReference();

		m_seq_imager_viewer->setImage(*image);

		// Only show frame stats when displaying the frame.  When the stack
		// is visible, on_stack_updated() has already set the stack stats above
		// (it is called synchronously inside show_preview_in_imager_viewer),
		// so don't overwrite them with per-frame stats.
		if (!m_imager_viewer->isShowingStack()) {
			ImageStats stats;
			if (conf.statistics_enabled) {
				stats = imageStats((const uint8_t*)(image->m_raw_data), image->m_width, image->m_height, image->m_pix_format);
			}
			m_imager_viewer->setImageStats(stats);
		}

		m_image_key = key;
		indigo_debug("IMAGER PREVIEW: %s\n", key.toUtf8().constData());
		return true;
	}
	return false;
}

void ImagerWindow::setup_preview(const char *agent) {
	int stretch_level, reference_channel;
	bool is_imager = false;
	if (!strncmp(agent, "Imager Agent", 12)) {
		is_imager = true;
		stretch_level = conf.preview_stretch_level;
		reference_channel = (conf.preview_color_balance == CB_AUTO) ? 0 : 2;
		change_agent_ccd_preview(agent, conf.preview_mode > GUIDER_COARSE_PREVIEW);
	} else if (!strncmp(agent, "Guider Agent", 12)) {
		is_imager = false;
		stretch_level = conf.guider_stretch_level;
		reference_channel = conf.guider_color_balance == CB_AUTO ? 0 : 2;
		change_agent_ccd_preview(agent, conf.preview_mode > NO_PREVIEWS);
	} else {
		return;
	}
	switch (conf.preview_mode) {
	case 0:
		break;
	case GUIDER_FINE_PREVIEW:
		if (is_imager) break;
		change_jpeg_settings_property(
			agent,
			93,
			stretch_params_lut[stretch_level].brightness,
			stretch_params_lut[stretch_level].contrast,
			reference_channel
		);
		break;
	case GUIDER_NORMAL_PREVIEW:
		if (is_imager) break;
		change_jpeg_settings_property(
			agent,
			89,
			stretch_params_lut[stretch_level].brightness,
			stretch_params_lut[stretch_level].contrast,
			reference_channel
		);
		break;
	case GUIDER_COARSE_PREVIEW:
		if (is_imager) break;
		change_jpeg_settings_property(
			agent,
			50,
			stretch_params_lut[stretch_level].brightness,
			stretch_params_lut[stretch_level].contrast,
			reference_channel
		);
		break;
	case ALL_FINE_PREVIEWS:
		change_jpeg_settings_property(
			agent,
			93,
			stretch_params_lut[stretch_level].brightness,
			stretch_params_lut[stretch_level].contrast,
			reference_channel
		);
		break;
	case ALL_NORMAL_PREVIEWS:
		change_jpeg_settings_property(
			agent,
			89,
			stretch_params_lut[stretch_level].brightness,
			stretch_params_lut[stretch_level].contrast,
			reference_channel
		);
		break;
	case ALL_COARSE_PREVIEWS:
		change_jpeg_settings_property(
			agent,
			50,
			stretch_params_lut[stretch_level].brightness,
			stretch_params_lut[stretch_level].contrast,
			reference_channel
		);
		break;
	default:
		break;
	}
}

bool ImagerWindow::show_preview_in_guider_viewer(QString &key) {
	preview_image *image = preview_cache.get(key);
	if (image) {
		m_guider_viewer->setImage(*image);
		m_guider_key = key;
		indigo_debug("GUIDER PREVIEW: %s\n", key.toUtf8().constData());
		return true;
	}
	return false;
}

void ImagerWindow::play_sound(int alarm) {
	if (conf.sound_notification_level) {
		switch (alarm) {
		case AIN_NO_SOUND:
			return;
		case AIN_ALERT_SOUND:
			if (m_sound_alert) m_sound_alert->play();
			return;
		case AIN_WARNING_SOUND:
			if (m_sound_warning) m_sound_warning->play();
			return;
		case AIN_OK_SOUND:
			if (conf.sound_notification_level > AIN_WARNING_SOUND) {
				if (m_sound_ok) m_sound_ok->play();
			}
			return;
		}
	}
}

void ImagerWindow::show_selected_preview_in_solver_tab(QString &solver_source) {
	if (solver_source.startsWith("Guider Agent") && m_visible_viewer != m_guider_viewer) {
		m_visible_viewer->parentWidget()->layout()->replaceWidget(m_visible_viewer, m_guider_viewer);
		m_visible_viewer->setVisible(false);
		m_visible_viewer = m_guider_viewer;
		m_guider_viewer->setVisible(true);
		m_imager_viewer->setVisible(false);
	} else if (!solver_source.startsWith("Guider Agent") && m_visible_viewer != m_imager_viewer) {
		m_visible_viewer->parentWidget()->layout()->replaceWidget(m_visible_viewer, m_imager_viewer);
		m_visible_viewer->setVisible(false);
		m_visible_viewer = m_imager_viewer;
		m_imager_viewer->setVisible(true);
	}
	if (ImageViewer *viewer = qobject_cast<ImageViewer*>(m_visible_viewer)) {
		viewer->showWCS(true);
	}
}

void ImagerWindow::on_tab_changed(int index) {
	update_scheduler_tab();
	bool showPolarOverlay = false;

	if (index == CAPTURE_TAB || index == FOCUSER_TAB || index == TELESCOPE_TAB) {
		if (m_visible_viewer != m_imager_viewer) {
			m_visible_viewer->parentWidget()->layout()->replaceWidget(m_visible_viewer, m_imager_viewer);
			m_visible_viewer = m_imager_viewer;
			m_imager_viewer->setVisible(true);
			m_guider_viewer->setVisible(false);
			m_sequence_editor2->setVisible(false);
			m_scheduler->setVisible(false);
		}

		if (index == TELESCOPE_TAB) {
			m_imager_viewer->showWCS(true);

			// Get the telescope tab widget
			QTabWidget* telescopeTabbar = nullptr;
			if (m_tools_tabbar->currentIndex() == TELESCOPE_TAB &&
				m_tools_tabbar->currentWidget()) {
				// Find the nested QTabWidget inside the telescope tab
				QList<QTabWidget*> childTabWidgets = m_tools_tabbar->currentWidget()->findChildren<QTabWidget*>();
				if (!childTabWidgets.isEmpty()) {
					telescopeTabbar = childTabWidgets.first();
				}
			}
			// Show polar alignment overlay when in telescope tab and on the polar align sub-tab
			if (telescopeTabbar) {
				showPolarOverlay = (
					telescopeTabbar->currentIndex() >= 0 &&
					telescopeTabbar->tabText(telescopeTabbar->currentIndex()) == "Polar align"
				);
			}
		} else {
			m_imager_viewer->showWCS(false);
		}
	} else if (index == SEQUENCE_TAB) {
		if (m_visible_viewer != m_sequence_editor2) {
			m_visible_viewer->parentWidget()->layout()->replaceWidget(m_visible_viewer, m_sequence_editor2);
			m_visible_viewer = m_sequence_editor2;
			m_guider_viewer->setVisible(false);
			m_imager_viewer->setVisible(false);
			m_scheduler->setVisible(false);
			m_sequence_editor2->setVisible(true);
		}
	} else if (index == SCHEDULER_TAB) {
		if (m_visible_viewer != m_scheduler) {
			m_visible_viewer->parentWidget()->layout()->replaceWidget(m_visible_viewer, m_scheduler);
			m_visible_viewer = m_scheduler;
			m_guider_viewer->setVisible(false);
			m_imager_viewer->setVisible(false);
			m_sequence_editor2->setVisible(false);
			m_scheduler->setVisible(true);
		}
	} else if (index == GUIDER_TAB) {
		if (m_visible_viewer != m_guider_viewer) {
			m_visible_viewer->parentWidget()->layout()->replaceWidget(m_visible_viewer, m_guider_viewer);
			m_visible_viewer = m_guider_viewer;
			m_guider_viewer->setVisible(true);
			m_imager_viewer->setVisible(false);
			m_sequence_editor2->setVisible(false);
			m_scheduler->setVisible(false);
		}
	} else if (index == SOLVER_TAB) {
		QString solver_source = m_solver_source_select1->currentText();
		show_selected_preview_in_solver_tab(solver_source);
	}
	if (index == FOCUSER_TAB) {
		if (m_max_focus_stars <= 0) {
			m_imager_viewer->showSelection(false);
			m_imager_viewer->showExtraSelection(false);
		} else if (m_max_focus_stars == 1) {
			m_imager_viewer->showSelection(true);
			m_imager_viewer->showExtraSelection(false);
		} else {
			m_imager_viewer->showSelection(true);
			m_imager_viewer->showExtraSelection(true);
		}
		m_imager_viewer->showReference(false);
	} else {
		m_imager_viewer->showSelection(false);
		m_imager_viewer->showExtraSelection(false);
		m_imager_viewer->showReference(conf.imager_show_reference);
	}
	togglePolarAlignmentOverlay(showPolarOverlay);
}

void ImagerWindow::on_create_preview(indigo_property *property, indigo_item *item, bool save_blob, bool saved_remotely) {
	char selected_agent[INDIGO_VALUE_SIZE];
	if (item == nullptr || item->blob.value == nullptr) {
		return;
	}

	if (
		get_selected_imager_agent(selected_agent) &&
		client_match_device_property(property, selected_agent, CCD_IMAGE_PROPERTY_NAME)
	) {
		if (m_indigo_item) {
			if (m_indigo_item->blob.value) {
				free(m_indigo_item->blob.value);
			}
			free(m_indigo_item);
			m_indigo_item = nullptr;
		}
		m_indigo_item = item;
		const stretch_config_t sconfig = {(uint8_t)conf.preview_stretch_level, (uint8_t)conf.preview_color_balance, conf.preview_bayer_pattern};
		preview_cache.create(property, m_indigo_item, sconfig);
		QString key = preview_cache.create_key(property, m_indigo_item);
		//preview_image *image = preview_cache.get(m_image_key);
		if (show_preview_in_imager_viewer(key, save_blob)) {
			indigo_debug("m_imager_viewer = %p", m_imager_viewer);
			m_imager_viewer->setText(QString("Unsaved") + QString(m_indigo_item->blob.format));
			m_imager_viewer->setToolTip(QString("Unsaved") + QString(m_indigo_item->blob.format));
			int size = (int)round(m_focus_star_radius->value() * 2 + 1);
			move_resize_focuser_selection(m_star_x->value(), m_star_y->value(), size);
		}
		indigo_debug("save_blob: %d", save_blob);
		if (save_blob && strcasecmp(".raw", m_indigo_item->blob.format)) {
			save_blob_item(m_indigo_item, saved_remotely);
			indigo_log("save_blob_item: %s", m_indigo_item->blob.format);
		}
	} else if (
		get_selected_imager_agent(selected_agent) &&
		client_match_device_property(property, selected_agent, CCD_PREVIEW_IMAGE_PROPERTY_NAME)
	) {
		if (m_indigo_item) {
			if (m_indigo_item->blob.value) {
				free(m_indigo_item->blob.value);
			}
			free(m_indigo_item);
			m_indigo_item = nullptr;
		}
		m_indigo_item = item;
		const stretch_config_t sconfig = {(uint8_t)conf.preview_stretch_level, (uint8_t)conf.preview_color_balance, conf.preview_bayer_pattern};
		preview_cache.create(property, m_indigo_item, sconfig);
		QString key = preview_cache.create_key(property, m_indigo_item);
		//preview_image *image = preview_cache.get(m_image_key);
		if (show_preview_in_imager_viewer(key)) {
			char message[PATH_LEN+100];
			indigo_debug("m_imager_viewer = %p", m_imager_viewer);
			m_imager_viewer->setText(QString("👁 Remote Image Preview"));
			m_imager_viewer->setToolTip(QString("👁 Remote Image Preview - not the actual file"));
			/*
			if (!m_last_remote_image_file.isEmpty()) {
				snprintf(message, sizeof(message), "%s Image saved remotely as '%s'", PREVIEW_REMOTE_INDICATOR, m_last_remote_image_file.toUtf8().constData());
				m_last_remote_image_file = QString();
				window_log(message);
			}
			*/
			int size = (int)round(m_focus_star_radius->value() * 2 + 1);
			move_resize_focuser_selection(m_star_x->value(), m_star_y->value(), size);
		}
	} else if (
		get_selected_imager_agent(selected_agent) &&
		client_match_device_property(property, selected_agent, AGENT_IMAGER_DOWNLOAD_IMAGE_PROPERTY_NAME)
	) {
		if (m_files_to_download.empty()) {
			m_sync_files_button->setText("Download images");
			set_widget_state(m_sync_files_button, INDIGO_OK_STATE);
		} else {
			char file_name[PATH_LEN] = {0};
			char message[PATH_LEN+100];
			char location[PATH_LEN];
			QString remote_name;
			indigo_property *p = properties.get(selected_agent, AGENT_IMAGER_DOWNLOAD_FILE_PROPERTY_NAME);
			if (p && p->count > 0) {
				remote_name = QString(p->items[0].text.value);
			}

			if (m_files_to_download.contains(remote_name)) {
				m_files_to_download.removeAll(remote_name);
				// the name is relative to the folder of the Imager Agent and may have subfolders,
				// they are kept under the local folder and a name pointing out of it is refused
				QString subdir, base;
				get_current_output_dir(location, conf.data_dir_prefix);
				QString local_dir = QDir::cleanPath(QDir::fromNativeSeparators(QString(location)));
				QString dir;
				bool safe = split_download_name(remote_name, subdir, base);
				if (safe) {
					dir = QDir::cleanPath(local_dir + "/" + subdir);
					safe = (dir == local_dir || dir.startsWith(local_dir + "/"));
				}
				if (!safe) {
					snprintf(message, sizeof(message), "Not downloaded: unsafe file name '%s'", remote_name.toUtf8().constData());
					window_log(message, INDIGO_BUSY_STATE);
				}
				strncpy(file_name, base.toUtf8().constData(), sizeof(file_name) - 1);
				char *c = safe ? strrchr(file_name, '.') : nullptr;
				if (c) {
					*c = '\0';
				}
				c = safe ? strrchr(file_name, '_') : nullptr;
				if (c && strlen(c+1) == 32) {
					*c = '\0';

					// Older indigo versions do not support %3I placeholder and is replaced by _3I
					// Remove _idx_3I pattern only if it's at the end (before the hash)
					char *idx_pos = strrchr(file_name, '_');
					if (idx_pos && strncmp(idx_pos, "_3I", 3) == 0 && idx_pos[3] == '\0') {
						*idx_pos = '\0';
						char *idx_pos2 = strrchr(file_name, '_');
						if (idx_pos2 && strncmp(idx_pos2, "_idx", 4) == 0 && idx_pos2[4] == '\0') {
							*idx_pos2 = '\0';
						} else { // put back "_" if "_idx" is not found
							*idx_pos = '_';
						}
					}

					// Remove _idxNNN pattern only if it's at the end (before the hash).
					idx_pos = strrchr(file_name, '_');
					if (
						idx_pos &&
						strncmp(idx_pos, "_idx", 4) == 0 &&
						idx_pos[4] >= '0' && idx_pos[4] <= '9' &&
						idx_pos[5] >= '0' && idx_pos[5] <= '9' &&
						idx_pos[6] >= '0' && idx_pos[6] <= '9' &&
						idx_pos[7] == '\0'
					) {
						*idx_pos = '\0';
					}

					// the format is appended to the local name too
					strncpy(item->blob.format, download_format(QString(item->blob.format)).toUtf8().constData(), sizeof(item->blob.format) - 1);
					QDir().mkpath(dir);
					QString prefix = QDir::toNativeSeparators(dir + "/" + QString(file_name));
					bool saved = false;
					if (snprintf(location, sizeof(location), "%s", prefix.toUtf8().constData()) < (int)sizeof(location) - 32) {
						saved = save_blob_item_with_prefix(item, location, file_name, false);
					}
					if (saved) {
						if (!conf.keep_images_on_server) {
							snprintf(message, sizeof(message), "%s Image saved as '%s' and removed remotely", DOWNLOAD_REMOVE_INDICATOR, file_name);
							QByteArray agent(selected_agent);
							QByteArray remote_file = remote_name.toUtf8();
							QtConcurrent::run([=]() {
								request_file_remove(agent.constData(), remote_file.constData());
							});
						} else {
							snprintf(message, sizeof(message), "%s Image saved as '%s' and kept remotely", DOWNLOAD_INDICATOR, file_name);
						}
						window_log(message);
					} else {
						snprintf(message, sizeof(message), "Error: can not save '%s'", remote_name.toUtf8().constData());
						window_log(message, INDIGO_ALERT_STATE);
					}
				}
				if (!m_files_to_download.empty()) {
					m_sync_files_button->setText("Cancel download");
					set_widget_state(m_sync_files_button, INDIGO_BUSY_STATE);
					m_download_progress->setValue(m_download_progress->value() + 1);
					m_download_progress->setFormat("Downloading %v of %m images...");
					// the list is changed in the main thread, Cancel clears it, the worker gets the names
					QByteArray agent(selected_agent);
					QByteArray next_file = m_files_to_download.at(0).toUtf8();
					QtConcurrent::run([=]() {
						request_file_download(agent.constData(), next_file.constData());
					});
				} else {
					m_sync_files_button->setText("Download images");
					set_widget_state(m_sync_files_button, INDIGO_OK_STATE);
					m_download_progress->setValue(m_download_progress->value() + 1);
					m_download_progress->setFormat("Downloaded %v images");
					window_log("Download complete");
				}
			}
		}
		free(item->blob.value);
		item->blob.value = nullptr;
		free(item);
	} else if (get_selected_guider_agent(selected_agent)) {
		if ((client_match_device_property(property, selected_agent, CCD_IMAGE_PROPERTY_NAME) && conf.preview_mode == NO_PREVIEWS) ||
			(client_match_device_property(property, selected_agent, CCD_PREVIEW_IMAGE_PROPERTY_NAME) && conf.preview_mode > NO_PREVIEWS)) {
			const stretch_config_t sconfig = {(uint8_t)conf.guider_stretch_level, (uint8_t)conf.guider_color_balance, BAYER_PAT_AUTO};
			preview_cache.create(property, item, sconfig);
			QString key = preview_cache.create_key(property, item);
			//preview_image *image = preview_cache.get(key);
			if (show_preview_in_guider_viewer(key)) {
				indigo_debug("m_guider_viewer = %p", m_guider_viewer);
				//m_guider_viewer->setText(QString("Guider: image") + QString(item->blob.format));
				int size = (int)round(m_guide_star_radius->value() * 2 + 1);
				move_resize_guider_selection(m_guide_star_x->value(), m_guide_star_y->value(), size);
			}
		} else {
			preview_cache.remove(property, item);
		}
		free(item->blob.value);
		item->blob.value = nullptr;
		free(item);
	} else {
		free(item->blob.value);
		item->blob.value = nullptr;
		free(item);
	}
}


void ImagerWindow::on_obsolete_preview(indigo_property *property, indigo_item *item){
	preview_cache.obsolete(property, item);
}

void ImagerWindow::on_remove_preview(indigo_property *property, indigo_item *item){
	preview_cache.remove(property, item);
}

void ImagerWindow::on_message_sent(indigo_property* property, char *message) {
	// the message of a property arrives here before the property, which is handled without it
	if (property && message && m_scheduler->wantsDevice(property->device)) {
		m_scheduler->noteMessage(property->device, property->name, QString::fromUtf8(message));
	}
	on_window_log(property, message);
	free(message);
}

void ImagerWindow::on_message_received(char *device_name, char *property_name, int property_state, char *message) {
	indigo_property *property = (indigo_property*)malloc(sizeof(indigo_property));
	if (property) {
		property->count = 0;
		snprintf(property->device, INDIGO_NAME_SIZE, "%s", device_name ? device_name : "");
		snprintf(property->name, INDIGO_NAME_SIZE, "%s", property_name ? property_name : "");
		property->state = (indigo_property_state)property_state;
	}

	// INDIGO 3 delivers the message of a property change apart from the change
	if (device_name && property_name && message && m_scheduler->wantsDevice(device_name)) {
		m_scheduler->noteMessage(device_name, property_name, QString::fromUtf8(message));
	}

	on_window_log(property, message);

	if (property) {
		free(property);
	}
	if (device_name) {
		free(device_name);
	}
	if (property_name) {
		free(property_name);
	}
	free(message);
}

void ImagerWindow::save_blob_item(indigo_item *item, bool saved_remotely) {
	if (item->blob.value != NULL) {
		char file_name[PATH_LEN] = {0};
		char message[PATH_LEN+100];
		char location[PATH_LEN];

		if ((m_fn_ctx.object_name == DEFAULT_OBJECT_NAME || m_fn_ctx.object_name.isEmpty()) && !conf.save_noname_images) {
			snprintf(message, sizeof(message), "⚠ Warning: image not saved locally, provide object name");
			window_log(message);
			return;
		}
		get_current_output_dir(location, conf.data_dir_prefix);
		if (save_blob_item_with_prefix(item, location, file_name)) {
			m_imager_viewer->setText(basename(file_name));
			m_imager_viewer->setToolTip(file_name);
			// what the camera did with this frame, a sequence of the scripting agent, also of a
			// scheduler task, sets the upload mode itself whatever the settings of Ain are
			char *indicator;
			if (saved_remotely) {
				indicator = SAVE_BOTH_INDICATOR;
			} else {
				indicator = SAVE_LOCAL_INDICATOR;
			}
			snprintf(message, sizeof(message), "%s Image saved locally as: '%s'", indicator, file_name);
			window_log(message);
		} else {
			snprintf(message, sizeof(message), "Error: can not save '%s'", file_name);
			window_log(message, INDIGO_ALERT_STATE);
		}
	}
}

/* C++ looks for method close - maybe name collision so... */
void close_fd(int fd) {
	close(fd);
}

bool ImagerWindow::save_blob_item_with_prefix(indigo_item *item, const char *prefix, char *file_name, bool auto_construct) {
	int fd;
	int file_no = 1;

	// this flag is used to easily merge files from different nights in one folder, default is remote (no time flag)
	char time_flag = 'r';
	QString object_name("");

	if (auto_construct) {
		QDateTime now = QDateTime::currentDateTime();
		if (now.time().hour() < 12) {
			time_flag = 'a';
		} else {
			time_flag = 'p';
		}

		// Sanitize helper: replace disallowed characters with '_'
		auto sanitize_str = [](const QString &s) -> QString {
			static const QString allowed = "-_. ()[]{}+=@#$%&!~^";
			QString out = s;
			for (int i = 0; i < out.size(); i++) {
				QChar c = out.at(i);
				if (!c.isLetterOrNumber() && !allowed.contains(c))
					out[i] = QChar('_');
			}
			return out;
		};

		// Build expanded filename from template
		QString name_template = conf.filename_template[0] != '\0' ? QString(conf.filename_template) : QString(DEFAULT_FILENAME_TEMPLATE);
		QString result = name_template;

		// %o - object name
		{
			QString obj = m_fn_ctx_snapshot.object_name.trimmed();
			if (obj.isEmpty()) obj = QString(DEFAULT_OBJECT_NAME);
			result.replace("%o", sanitize_str(obj));
		}

		// %F - frame type
		result.replace("%F", sanitize_str(m_fn_ctx_snapshot.frame_type.isEmpty() ? QString("Light") : m_fn_ctx_snapshot.frame_type));

		// %C - filter name
		{
			QString filter = m_fn_ctx_snapshot.filter_name.trimmed();
			if (filter.isEmpty()) filter = "NA";
			result.replace("%C", sanitize_str(filter));
		}

		// %nE or %E - exposure time
		{
			QRegularExpression re_nE("%(\\d)E");
			QRegularExpressionMatchIterator it = re_nE.globalMatch(result);
			// Collect replacements to avoid invalidating iterators
			QList<QPair<QString, QString>> repl;
			while (it.hasNext()) {
				QRegularExpressionMatch m2 = it.next();
				int n = m2.captured(1).toInt();
				repl.append({m2.captured(0), QString::number(m_fn_ctx_snapshot.exposure_time, 'f', n)});
			}
			for (auto &p : repl) {
				result.replace(p.first, p.second);
			}

			// %E - auto precision exposure
			if (result.contains("%E")) {
				double exp = m_fn_ctx_snapshot.exposure_time;
				int digits = 0;
				if (exp < 0.001) {
					digits = 4;
				} else if (exp < 0.01) {
					digits = 3;
				} else if (exp < 0.1) {
					digits = 2;
				} else if (exp < 1) {
					digits = 1;
				}
				result.replace("%E", QString::number(exp, 'f', digits));
			}
		}

		// %T or %nT - sensor target temperature (n = decimal digits 0-5, default 0; clamped to 5)
		QRegularExpression re_T("%([0-9]?)T");
		QRegularExpressionMatch m = re_T.match(result);
		while (m.hasMatch()) {
			QString t = "NA";
			if (m_fn_ctx_snapshot.cooler_controls_available && m_fn_ctx_snapshot.cooler_on) {
				int digits = m.captured(1).isEmpty() ? 0 : qMin(m.captured(1).toInt(), 5);
				t = QString::number(m_fn_ctx_snapshot.set_temp, 'f', digits);
			}
			result.replace(m.capturedStart(), m.capturedLength(), t);
			m = re_T.match(result);
		}

		// %D, %-D, %.D - date
		result.replace("%-D", now.toString("yyyy-MM-dd"));
		result.replace("%.D", now.toString("yyyy.MM.dd"));
		result.replace("%D", now.toString("yyyyMMdd"));

		// %H, %-H, %.H - time
		result.replace("%-H", now.toString("HH-mm-ss"));
		result.replace("%.H", now.toString("HH.mm.ss"));
		result.replace("%H", now.toString("HHmmss"));

		// %R - resolution (WxH from frame ROI)
		result.replace("%R", QString("%1x%2").arg(m_fn_ctx_snapshot.roi_w).arg(m_fn_ctx_snapshot.roi_h));

		// %B - binning
		{
			int bx = m_fn_ctx_snapshot.bin_x;
			int by = m_fn_ctx_snapshot.bin_y;
			QString bin_str;
			if (bx == by) {
				bin_str = QString("BIN%1").arg(bx);
			} else {
				bin_str = QString("BIN%1x%2").arg(bx).arg(by);
			}
			result.replace("%B", bin_str);
		}

		// %G - gain
		result.replace("%G", QString::number(m_fn_ctx_snapshot.gain));

		// %O - offset
		result.replace("%O", QString::number(m_fn_ctx_snapshot.offset));

		// %P - focuser position (NA if no focuser selected)
		{
			QString pos = (m_focuser_select->currentData().toString().compare("NONE") == 0 || m_focuser_select->count() == 0)
				? QString("NA")
				: QString::number(m_fn_ctx_snapshot.focus_pos);
			result.replace("%P", pos);
		}

		// %nI - prefix/extension based sequential index (like INDIGO %nI)
		// %I (no digit) is treated as %3I
		{
			result.replace(QRegularExpression("%(?!\\d)I"), "%3I");

			QRegularExpression re_nI("%(\\d)I");
			QRegularExpressionMatch m_nI = re_nI.match(result);
			if (m_nI.hasMatch()) {
				int n = m_nI.captured(1).toInt();
				if (n < 1 || n > 5) n = 3;

				// Prefix = everything before %nI; extension = blob format
				// The suffix *after* %nI is intentionally not used for matching,
				// matching INDIGO behaviour: only prefix + digits + extension must agree.
				QString file_prefix = result.left(m_nI.capturedStart());
				QString ext = QString(item->blob.format);

				// Build regex: <prefix><one-or-more-digits><anything><ext>
				QRegularExpression scan_re(
					"^" + QRegularExpression::escape(file_prefix) +
					"(\\d+)" +
					".*" +
					QRegularExpression::escape(ext) + "$"
				);

				int max_index = 0;
				QDir scan_dir = QDir(QString(prefix));
				for (const QString &entry : scan_dir.entryList(QDir::Files)) {
					QRegularExpressionMatch em = scan_re.match(entry);
					if (!em.hasMatch()) continue;
					bool ok = false;
					int idx = em.captured(1).toInt(&ok);
					if (ok && idx > max_index) {
						max_index = idx;
					}
				}

				QString idx_str = QString("%1").arg(max_index + 1, n, 10, QChar('0'));
				result.replace(m_nI.capturedStart(), m_nI.capturedLength(), idx_str);

				// Any additional %nI placeholders are replaced with n-1 zeros followed by 1 (i.e. the "first" index)
				// If n is 0 or >5, use 3 digits.
				QRegularExpressionMatchIterator rest = re_nI.globalMatch(result);
				while (rest.hasNext()) {
					QRegularExpressionMatch rm = rest.next();
					int rn = rm.captured(1).toInt();
					if (rn < 1 || rn > 5) rn = 3;
					result.replace(rm.capturedStart(), rm.capturedLength(), QString(rn - 1, QChar('0')) + QChar('1'));
					rest = re_nI.globalMatch(result); // restart after modification
				}
			}
		}

		// Replace any remaining unrecognised %X placeholders: % -> _
		result.replace(QRegularExpression("%"), "_");

		object_name = result;
	}

	do {
		sprintf(file_name, "%s%s_%c%03d%s", prefix, object_name.toUtf8().constData(), time_flag, file_no++, item->blob.format);
#if defined(INDIGO_WINDOWS)
		fd = open(file_name, O_CREAT | O_WRONLY | O_EXCL | O_BINARY, S_IRUSR | S_IWUSR);
#else
		fd = open(file_name, O_CREAT | O_WRONLY | O_EXCL, S_IRUSR | S_IWUSR);
#endif
	} while ((fd < 0) && (errno == EEXIST));

	if (fd < 0) {
		return false;
	} else {
		write(fd, item->blob.value, item->blob.size);
		close_fd(fd);
	}
	return true;
}

bool ImagerWindow::save_blob_item(indigo_item *item, char *file_name) {
	int fd;

#if defined(INDIGO_WINDOWS)
	fd = open(file_name, O_CREAT | O_WRONLY | O_BINARY, S_IRUSR | S_IWUSR);
#else
	fd = open(file_name, O_CREAT | O_WRONLY, S_IRUSR | S_IWUSR);
#endif
	if (fd < 0) {
		return false;
	} else {
		write(fd, item->blob.value, item->blob.size);
		close_fd(fd);
	}
	return true;
}


void ImagerWindow::on_servers_act() {
	mIndigoServers->show();
}


void ImagerWindow::on_service_config_act() {
	char selected_agent[INDIGO_NAME_SIZE];
	get_selected_imager_agent(selected_agent);
	QString service(selected_agent);
	int pos = service.indexOf('@');
	if (pos > 0) {
		service = service.mid(pos);
		service = service.trimmed();
		/* agent can be lowecace so try both */
		QString agent = "Configuration Agent " + service;
		m_config_dialog->setActiveAgent(agent);
		indigo_debug("CONFIG: %s", agent.toUtf8().constData());
		agent = "Configuration agent " + service;
		m_config_dialog->setActiveAgent(agent);
	} else {
		m_config_dialog->setActiveAgent("Configuration Agent");
	}
	m_config_dialog->show();
}


void ImagerWindow::on_start_control_panel_act() {
	QtConcurrent::run([=]() {
#ifdef INDIGO_WINDOWS
		QStringList paths = QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
		QString fileName;
		for (int i = 0; i < paths.length(); i++) {
			QFileInfo info(paths[i] + "/INDIGO Control Panel.lnk");
			fileName = info.symLinkTarget();
			if (!fileName.isEmpty()) break;
		}
		if (fileName.isEmpty()) {
			QFileInfo info("C:/ProgramData/Microsoft/Windows/Start Menu/Programs/INDIGO Control Panel.lnk");
			fileName = info.symLinkTarget();
		}
		QProcess process;
		bool success = process.startDetached("\""+fileName+"\"");
		if (!success) {
			window_log("Error: INDIGO Control Panel could not be started. Is it installed?");
		}
#else
		QProcess process;
		bool success = process.startDetached("indigo_control_panel");
		if (!success) {
			window_log("Error: INDIGO Control Panel could not be started. Is it in your path?");
		}
#endif
	});
}


void ImagerWindow::on_save_config(ConfigItem configItem) {
	indigo_debug("[SAVE CONFIG] %s, %d", configItem.configAgent.toUtf8().constData(), configItem.saveDeviceConfigs);
	char agent[INDIGO_VALUE_SIZE];
	char config[INDIGO_VALUE_SIZE];
	strncpy(agent, configItem.configAgent.toUtf8().constData(), INDIGO_VALUE_SIZE);
	strncpy(config, configItem.configName.toUtf8().constData(), INDIGO_VALUE_SIZE);
	static bool autosave;
	autosave = configItem.saveDeviceConfigs;
	QtConcurrent::run([=]() {
		change_config_agent_save(agent, config, autosave);
	});
}


void ImagerWindow::on_load_config(ConfigItem configItem) {
	indigo_debug("[LOAD CONFIG] %s, %d", configItem.configAgent.toUtf8().constData(), configItem.saveDeviceConfigs);
	char agent[INDIGO_VALUE_SIZE];
	char config[INDIGO_VALUE_SIZE];
	static bool unload;
	unload = configItem.unloadDrivers;
	strncpy(agent, configItem.configAgent.toUtf8().constData(), INDIGO_VALUE_SIZE);
	strncpy(config, configItem.configName.toUtf8().constData(), INDIGO_VALUE_SIZE);
	QtConcurrent::run([=]() {
		change_config_agent_load(agent, config, unload);
	});
}

void ImagerWindow::on_delete_config(ConfigItem configItem) {
	static indigo_property enumerate_last = {0};
	strncpy(enumerate_last.device, configItem.configAgent.toUtf8().constData(), INDIGO_NAME_SIZE);
	strncpy(enumerate_last.name, AGENT_CONFIG_LAST_CONFIG_PROPERTY_NAME, INDIGO_NAME_SIZE);
	indigo_debug("[DELETE CONFIG] %s, %d", configItem.configAgent.toUtf8().constData(), configItem.saveDeviceConfigs);
	char agent[INDIGO_VALUE_SIZE];
	char config[INDIGO_VALUE_SIZE];
	strncpy(agent, configItem.configAgent.toUtf8().constData(), INDIGO_VALUE_SIZE);
	strncpy(config, configItem.configName.toUtf8().constData(), INDIGO_VALUE_SIZE);
	QtConcurrent::run([=]() {
		change_config_agent_delete(agent, config);
		indigo_enumerate_properties(nullptr, &enumerate_last);
	});
}

void ImagerWindow::on_config_agent_changed(QString configAgent) {
	static indigo_property enumerate_config = {0};
	static indigo_property enumerate_last = {0};
	static indigo_property enumerate_settings = {0};
	if(configAgent.isEmpty()) return;
	strncpy(enumerate_config.device, configAgent.toUtf8().constData(), INDIGO_NAME_SIZE);
	strncpy(enumerate_config.name, AGENT_CONFIG_LOAD_PROPERTY_NAME, INDIGO_NAME_SIZE);
	strncpy(enumerate_last.device, configAgent.toUtf8().constData(), INDIGO_NAME_SIZE);
	strncpy(enumerate_last.name, AGENT_CONFIG_LAST_CONFIG_PROPERTY_NAME, INDIGO_NAME_SIZE);
	strncpy(enumerate_settings.device, configAgent.toUtf8().constData(), INDIGO_NAME_SIZE);
	strncpy(enumerate_settings.name, AGENT_CONFIG_SETUP_PROPERTY_NAME, INDIGO_NAME_SIZE);
	QtConcurrent::run([=]() {
		indigo_enumerate_properties(nullptr, &enumerate_config);
		indigo_enumerate_properties(nullptr, &enumerate_last);
		indigo_enumerate_properties(nullptr, &enumerate_settings);
	});
}

void ImagerWindow::on_image_save_act() {
	if (!m_indigo_item) return;
	char message[PATH_LEN+100];
	QString format = m_indigo_item->blob.format;
	QString qlocation = QDir::toNativeSeparators(QDir::homePath());
	QString file_name = QFileDialog::getSaveFileName(this,
		tr("Save image"), qlocation,
		QString("Image (*") + format + QString(")"));

	if (file_name == "") return;

	if (!file_name.endsWith(m_indigo_item->blob.format,Qt::CaseInsensitive)) file_name += m_indigo_item->blob.format;

	if (save_blob_item(m_indigo_item, file_name.toUtf8().data())) {
		m_imager_viewer->setText(basename(file_name.toUtf8().data()));
		m_imager_viewer->setToolTip(file_name);
		snprintf(message, sizeof(message), "%s Image saved as '%s'", DOWNLOAD_INDICATOR, file_name.toUtf8().data());
		window_log(message);
	} else {
		snprintf(message, sizeof(message), "Error: Can not save image as '%s'", file_name.toUtf8().data());
		window_log(message, INDIGO_ALERT_STATE);
	}
}

void ImagerWindow::on_output_settings_act() {
	char message[PATH_LEN+100];
	QString qlocation = QDir::toNativeSeparators(QDir::homePath());
	if (conf.data_dir_prefix[0] != '\0') qlocation = QString(conf.data_dir_prefix);

	FilenameTemplateDialog template_dialog(
		qlocation,
		conf.filename_template[0] != '\0' ? QString(conf.filename_template) : QString(DEFAULT_FILENAME_TEMPLATE),
		this
	);
	if (template_dialog.exec() != QDialog::Accepted) return;

	QString dir = template_dialog.directory();
	QString name_template = template_dialog.filenameTemplate();
	if (dir.isEmpty()) return;

	QFileInfo dir_info(QDir::toNativeSeparators(dir));
	if(!dir_info.isWritable()) {
		snprintf(message, sizeof(message), "Selected directory '%s' is not writable. Using the old one.", dir.toUtf8().data());
		window_log(message, INDIGO_ALERT_STATE);
		return;
	}

	strncpy(conf.data_dir_prefix, dir.toUtf8().data(), PATH_LEN);
	strncpy(conf.filename_template, name_template.toUtf8().data(), INDIGO_VALUE_SIZE);
	snprintf(message, sizeof(message), "Images will be saved to: '%s/%s/YYYY-MM-DD/%s'", conf.data_dir_prefix, AIN_DATA_DIR, conf.filename_template);
	window_log(message);
	write_conf();
}

void ImagerWindow::on_exit_act() {
	QApplication::quit();
}


void ImagerWindow::on_blobs_changed(bool status) {
	conf.blobs_enabled = status;
	IndigoClient::instance().enable_blobs(status);
	emit(enable_blobs(status));
	if (status) window_log("BLOBs enabled");
	else window_log("BLOBs disabled");
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_save_noname_images_changed(bool status) {
	conf.save_noname_images = status;
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_sound_notifications_nosound() {
	conf.sound_notification_level = AIN_NO_SOUND;
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_sound_notifications_warning() {
	conf.sound_notification_level = AIN_WARNING_SOUND;
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_sound_notifications_all() {
	conf.sound_notification_level = AIN_OK_SOUND;
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_restore_window_size_changed(bool status) {
	conf.restore_window_size = status;
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_compact_window_layout_changed(bool enabled) {
	conf.compact_window_layout = enabled;
	write_conf();

	if (m_form_layout->indexOf(mLog) != -1 && !enabled) {
		m_form_layout->removeWidget(mLog);
		m_property_layout->addWidget(mLog, 15);
	} else if (m_property_layout->indexOf(mLog) != -1 && enabled) {
		m_property_layout->removeWidget(mLog);
		m_form_layout->addWidget(mLog, 15);
	}

	m_form_layout->update();
	m_property_layout->update();
	mLog->update();
	this->update();

	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_bonjour_changed(bool status) {
	conf.auto_connect = status;
	mServiceModel->enable_auto_connect(conf.auto_connect);
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}


void ImagerWindow::on_use_suffix_changed(bool status) {
	conf.indigo_use_host_suffix = status;
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}


void ImagerWindow::on_use_state_icons_changed(bool status) {
	conf.use_state_icons = status;
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}


void ImagerWindow::on_require_confirmtion(bool status) {
	conf.require_confirmation = status;
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}


void ImagerWindow::on_use_system_locale_changed(bool status) {
	conf.use_system_locale = status;
	write_conf();
	if (conf.use_system_locale){
		window_log("Locale specific decimal separator will be used on next application start");
	} else {
		window_log("Dot decimal separator will be used on next application start");
	}
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_imager_stretch_changed(int level) {
	conf.preview_stretch_level = (preview_stretch)level;
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];
		get_selected_imager_agent(selected_agent);
		setup_preview(selected_agent);
	});
	const stretch_config_t sc = {(uint8_t)conf.preview_stretch_level, (uint8_t)conf.preview_color_balance, conf.preview_bayer_pattern};
	preview_cache.recreate(m_image_key, sc);
	if (m_imager_viewer->isShowingStack()) {
		on_stack_updated();
	} else {
		show_preview_in_imager_viewer(m_image_key);
	}
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_imager_debayer_changed(uint32_t bayer_pat) {
	conf.preview_bayer_pattern = bayer_pat;
	const stretch_config_t sc = {(uint8_t)conf.preview_stretch_level, (uint8_t)conf.preview_color_balance, conf.preview_bayer_pattern};
	preview_cache.recreate(m_image_key, m_indigo_item, sc);
	if (m_imager_viewer->isShowingStack()) {
		on_stack_updated();
	} else {
		show_preview_in_imager_viewer(m_image_key);
	}
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_imager_cb_changed(int balance) {
	conf.preview_color_balance = (color_balance)balance;
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];
		get_selected_imager_agent(selected_agent);
		setup_preview(selected_agent);
	});
	const stretch_config_t sc = {(uint8_t)conf.preview_stretch_level, (uint8_t)conf.preview_color_balance, conf.preview_bayer_pattern};
	preview_cache.recreate(m_image_key, sc);
	if (m_imager_viewer->isShowingStack()) {
		on_stack_updated();
	} else {
		show_preview_in_imager_viewer(m_image_key);
	}
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_guider_stretch_changed(int level) {
	conf.guider_stretch_level = (preview_stretch)level;
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];
		get_selected_guider_agent(selected_agent);
		setup_preview(selected_agent);
	});
	const stretch_config_t sc = {(uint8_t)conf.guider_stretch_level, (uint8_t)conf.guider_color_balance, BAYER_PAT_AUTO};
	preview_cache.recreate(m_guider_key, sc);
	show_preview_in_guider_viewer(m_guider_key);
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_guider_cb_changed(int balance) {
	conf.guider_color_balance = (color_balance)balance;
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];
		get_selected_guider_agent(selected_agent);
		setup_preview(selected_agent);
	});
	const stretch_config_t sc = {(uint8_t)conf.guider_stretch_level, (uint8_t)conf.guider_color_balance, BAYER_PAT_AUTO};
	preview_cache.recreate(m_guider_key, sc);
	show_preview_in_guider_viewer(m_guider_key);
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_antialias_view(bool status) {
	conf.antialiasing_enabled = status;
	m_imager_viewer->enableAntialiasing(status);
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::reset_live_stack() {
	if (!conf.live_stacking_enabled || !m_imager_viewer) return;
	QMetaObject::invokeMethod(this, [this]() {
		m_stacker->resetStack();
		indigo_debug("Live stack reset\n");
	}, Qt::AutoConnection);
}

void ImagerWindow::on_live_stack_reset() {
	m_stacker->resetStack();
	m_imager_viewer->setImageStats(ImageStats{});
	preview_image *image = preview_cache.get(m_image_key);
	if (image && image->m_raw_data != nullptr) {
		// Re-seed the fresh stack with the last frame so stacking resumes
		// from a meaningful base rather than an empty accumulator.
		const bool align = (m_fn_ctx.frame_type.compare("Light", Qt::CaseInsensitive) == 0);
		m_stacker->addImage(image, align);
		if (m_imager_viewer->isShowingStack()) {
			on_stack_updated();
		} else {
			m_imager_viewer->setImage(*image);
			ImageStats stats;
			if (conf.statistics_enabled) {
				stats = imageStats((const uint8_t*)image->m_raw_data, image->m_width, image->m_height, image->m_pix_format);
			}
			m_imager_viewer->setImageStats(stats);
		}
	} else if (image) {
		m_imager_viewer->setImage(*image);
	}
	window_log("Live stack reset");
}

void ImagerWindow::on_live_stack_changed(bool status) {
	conf.live_stacking_enabled = status;
	m_imager_viewer->showStackButton(status);
	// Reset accumulator whenever live stacking is toggled on or off.
	reset_live_stack();
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_stack_updated() {
	preview_image *stack = m_stacker->currentStack();
	if (!stack) return;
	const stretch_config_t sc = {
		(uint8_t)conf.preview_stretch_level,
		(uint8_t)conf.preview_color_balance,
		conf.preview_bayer_pattern
	};
	stretch_preview(stack, sc);
	m_imager_viewer->setImage(*stack);
	ImageStats stats;
	if (conf.statistics_enabled) {
		stats = imageStats((const uint8_t*)stack->m_raw_data, stack->m_width, stack->m_height, stack->m_pix_format);
	}
	stats.stack_count = m_stacker->stackCount();
	m_imager_viewer->setImageStats(stats);
	delete stack;
}

void ImagerWindow::on_imager_show_reference(bool status) {
	conf.imager_show_reference = status;
	on_tab_changed(m_tools_tabbar->currentIndex());
	//m_imager_viewer->showReference(status);
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_statistics_show(bool enabled) {
	conf.statistics_enabled = enabled;
	if (m_imager_viewer->isShowingStack()) {
		if (enabled)
			on_stack_updated(); // re-stretches stack and sets stack stats
		else
			m_imager_viewer->setImageStats(ImageStats());
	} else {
		preview_image *image = preview_cache.get(m_image_key);
		if (image) {
			ImageStats stats;
			if (enabled)
				stats = imageStats((const uint8_t*)(image->m_raw_data), image->m_width, image->m_height, image->m_pix_format);
			m_imager_viewer->setImageStats(stats);
		}
	}
	write_conf();
}

void ImagerWindow::on_antialias_guide_view(bool status) {
	conf.guider_antialiasing_enabled = status;
	m_guider_viewer->enableAntialiasing(status);
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_guide_show_rd_drift() {
	conf.guider_display = SHOW_RA_DEC_DRIFT;
	select_guider_data(conf.guider_display);
	redraw_guider_data();
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_guide_show_rd_s_drift() {
	if (m_guider_focal_lenght->value() <= 0) {
		window_log("Warning: Focal length of the guide scope not set, data will be displayed in pixels");
	}
	conf.guider_display = SHOW_RA_DEC_S_DRIFT;
	select_guider_data(conf.guider_display);
	redraw_guider_data();
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_guide_show_rd_pulse() {
	conf.guider_display = SHOW_RA_DEC_PULSE;
	select_guider_data(conf.guider_display);
	redraw_guider_data();
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_guide_show_xy_drift() {
	conf.guider_display = SHOW_X_Y_DRIFT;
	select_guider_data(conf.guider_display);
	redraw_guider_data();
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_guide_rmse_session() {
	conf.guider_rmse_display = SHOW_RMSE_SESSION;
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_guide_rmse_short_term() {
	conf.guider_rmse_display = SHOW_RMSE_SHORT_TERM;
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_preview_mode_off() {
	conf.preview_mode = NO_PREVIEWS;
	write_conf();
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];

		get_selected_imager_agent(selected_agent);
		setup_preview(selected_agent);

		get_selected_guider_agent(selected_agent);
		setup_preview(selected_agent);
	});
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_preview_mode_fine_guider() {
	conf.preview_mode = GUIDER_FINE_PREVIEW;
	write_conf();
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];

		get_selected_imager_agent(selected_agent);
		setup_preview(selected_agent);

		get_selected_guider_agent(selected_agent);
		setup_preview(selected_agent);
	});
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_preview_mode_normal_guider() {
	conf.preview_mode = GUIDER_NORMAL_PREVIEW;
	write_conf();
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];

		get_selected_imager_agent(selected_agent);
		setup_preview(selected_agent);

		get_selected_guider_agent(selected_agent);
		setup_preview(selected_agent);
	});
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_preview_mode_coarse_guider() {
	conf.preview_mode = GUIDER_COARSE_PREVIEW;
	write_conf();
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];

		get_selected_imager_agent(selected_agent);
		setup_preview(selected_agent);

		get_selected_guider_agent(selected_agent);
		setup_preview(selected_agent);
	});
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_preview_mode_fine_all() {
	conf.preview_mode = ALL_FINE_PREVIEWS;
	write_conf();
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];

		get_selected_imager_agent(selected_agent);
		setup_preview(selected_agent);

		get_selected_guider_agent(selected_agent);
		setup_preview(selected_agent);
	});
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_preview_mode_normal_all() {
	conf.preview_mode = ALL_NORMAL_PREVIEWS;
	write_conf();
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];

		get_selected_imager_agent(selected_agent);
		setup_preview(selected_agent);

		get_selected_guider_agent(selected_agent);
		setup_preview(selected_agent);
	});
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_preview_mode_coarse_all() {
	conf.preview_mode = ALL_COARSE_PREVIEWS;
	write_conf();
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];

		get_selected_imager_agent(selected_agent);
		setup_preview(selected_agent);

		get_selected_guider_agent(selected_agent);
		setup_preview(selected_agent);
	});
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_guider_save_log(bool status) {
	conf.guider_save_log = status;
	write_conf();
	char time_str[255];
	if (conf.guider_save_log) {
		if (m_guide_log == nullptr) {
			char file_name[PATH_LEN];
			char path[PATH_LEN];
			get_date_jd(time_str);
			get_current_output_dir(path, conf.data_dir_prefix);
			snprintf(file_name, sizeof(file_name), "%s" AIN_GUIDER_LOG_NAME_FORMAT, path, time_str);
			m_guide_log = fopen(file_name, "a+");
			if (m_guide_log) {
				get_timestamp(time_str);
				fprintf(m_guide_log, "\nLog started at %s\n", time_str);
				fflush(m_guide_log);
			} else {
				window_log("Can not open guider log file.", INDIGO_ALERT_STATE);
			}
		}
	} else {
		if (m_guide_log) {
			get_timestamp(time_str);
			fprintf(m_guide_log, "Log finished at %s\n", time_str);
			fclose(m_guide_log);
			m_guide_log = nullptr;
		}
	}
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_indigo_save_log(bool status) {
	conf.indigo_save_log = status;
	write_conf();

	if (status) {
		char time_str[PATH_LEN];
		char file_name[PATH_LEN];
		char path[PATH_LEN];
		get_date_jd(time_str);
		get_current_output_dir(path, conf.data_dir_prefix);
		snprintf(file_name, sizeof(file_name), "%s" AIN_INDIGO_LOG_NAME_FORMAT, path, time_str);
		freopen(file_name,"a+", stderr);
	} else {
#ifndef INDIGO_WINDOWS
		fflush(stderr);
		dup2(m_stderr, STDERR_FILENO);
		setvbuf(stderr, NULL, _IONBF, 0);
#else
		indigo_log("On Windows INDIGO log can not be stopped for the current session, it will take effect on Ain restart.");
#endif
	}
	int major, minor, build;
	if (indigo_get_log_level() >= INDIGO_LOG_DEBUG) {
		indigo_get_version(&major, &minor, &build);
		indigo_debug("%s: Ain Imager v.%s using INDIGO framework v.%d.%d-%d (Qt v.%s)", __FUNCTION__, AIN_VERSION, major, minor, build, QT_VERSION_STR);
	}
}

void ImagerWindow::on_log_error() {
	conf.indigo_log_level = INDIGO_LOG_ERROR;
	indigo_set_log_level(conf.indigo_log_level);
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_log_info() {
	indigo_debug("%s\n", __FUNCTION__);
	conf.indigo_log_level = INDIGO_LOG_INFO;
	indigo_set_log_level(conf.indigo_log_level);
	write_conf();
}

void ImagerWindow::on_log_debug() {
	indigo_debug("%s\n", __FUNCTION__);
	conf.indigo_log_level = INDIGO_LOG_DEBUG;
	indigo_set_log_level(conf.indigo_log_level);
	write_conf();
}

void ImagerWindow::on_log_trace() {
	indigo_debug("%s\n", __FUNCTION__);
	conf.indigo_log_level = INDIGO_LOG_TRACE;
	indigo_set_log_level(conf.indigo_log_level);
	write_conf();
}

void ImagerWindow::on_acl_load_act() {
	QString filter = "INDIGO Device Access Control (*.idac);; All files (*)";
	QString file_name = QFileDialog::getOpenFileName(this, "Load Device ACL...", QDir::currentPath(), filter);
	if (!file_name.isNull()) {
		char fname[PATH_MAX];
		strcpy(fname, file_name.toStdString().c_str());
		char message[PATH_MAX];
		indigo_clear_device_tokens();
		if (indigo_load_device_tokens_from_file(fname)) {
			snprintf(message, PATH_MAX, "Current device ACL cleared, new device ACL loaded from '%s'", fname);
		} else {
			snprintf(message, PATH_MAX, "Current device ACL cleared but failed to load device ACL from '%s'", fname);
		}
		window_log(message);
	}
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_acl_append_act() {
	QString filter = "INDIGO Device Access Control (*.idac);; All files (*)";
	QString file_name = QFileDialog::getOpenFileName(this, "Append to device ACL...", QDir::currentPath(), filter);
	if (!file_name.isNull()) {
		char fname[PATH_MAX];
		strcpy(fname, file_name.toStdString().c_str());
		char message[PATH_MAX];
		if (indigo_load_device_tokens_from_file(fname)) {
			snprintf(message, PATH_MAX, "Appended to device ACL from '%s'", fname);
		} else {
			snprintf(message, PATH_MAX, "Failed to append to device ACL form '%s'", fname);
		}
		window_log(message);
	}
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_acl_save_act() {
	QString filter = "INDIGO Device Access Control (*.idac);; All files (*)";
	QString file_name = QFileDialog::getSaveFileName(this, "Save device ACL As...", QDir::currentPath(), filter);
	if (!file_name.isNull()) {
		char fname[PATH_MAX];
		strcpy(fname, file_name.toStdString().c_str());
		char message[PATH_MAX];
		if (indigo_save_device_tokens_to_file(fname)) {
			snprintf(message, PATH_MAX, "Device ACL saved as '%s'", fname);
		} else {
			snprintf(message, PATH_MAX, "Failed to save device ACL as '%s'", fname);
		}
		window_log(message);
	}
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_acl_clear_act() {
	indigo_clear_device_tokens();
	window_log("Device ACL cleared");
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::on_user_guide_act() {
  QDesktopServices::openUrl(QUrl(AIN_USERS_GUIDE_URL, QUrl::TolerantMode));
}

void ImagerWindow::on_about_act() {
	int major, minor, build;
	indigo_get_version(&major, &minor, &build);
	char indigo_version[50];
	sprintf(indigo_version, "%d.%d-%d", major, minor, build);
	QMessageBox msgBox(this);
	int platform_bits = sizeof(void*) * 8;
	QPixmap pixmap(":resource/indigo_logo.png");
	msgBox.setWindowTitle("About Ain Imager");
	msgBox.setTextFormat(Qt::RichText);
	msgBox.setIconPixmap(pixmap.scaledToWidth(96, Qt::SmoothTransformation));
	msgBox.setText(
		"<b>Ain INDIGO Imager</b><br>"
		"Version "
		AIN_VERSION
		" (" + QString::number(platform_bits) + "bit) <br>"
		"<br>INDIGO framework version " + QString(indigo_version) + "<br>"
		"<br>Qt version: " + QT_VERSION_STR + "<br>"
		"<br>"
		"Author:<br>"
		"Rumen G.Bogdanovski<br>"
		"You can use this software under the terms of <b>INDIGO Astronomy open-source license</b><br><br>"
		"Copyright ©2020-" + YEAR_NOW + ", The INDIGO Initiative.<br>"
		"<a href='http://www.indigo-astronomy.org'>http://www.indigo-astronomy.org</a>"
	);
	msgBox.exec();
	indigo_debug("%s\n", __FUNCTION__);
}

void ImagerWindow::togglePolarAlignmentOverlay(bool show) {
	if (!m_polarAlignWidget || !m_imager_viewer) return;

	if (show) {
		QRect visibleRect = m_imager_viewer->getImageFrameRect();

		const int overlayWidth = 380;
		const int overlayHeight = 240;

		// Center the overlay in the image frame
		int x = visibleRect.x() + (visibleRect.width() - overlayWidth) / 2;
		int y = visibleRect.y() + (visibleRect.height() - overlayHeight) / 2;

		m_polarAlignWidget->setGeometry(x, y, overlayWidth, overlayHeight);
		m_polarAlignWidget->setAttribute(Qt::WA_TransparentForMouseEvents, true);
		m_polarAlignWidget->setWidgetOpacity(0.5);
		m_polarAlignWidget->raise();
		m_imager_viewer->enableSNRMode(false);
		m_polarAlignWidget->setVisible(true);
	} else {
		m_imager_viewer->enableSNRMode(true);
		m_polarAlignWidget->setVisible(false);
	}
}

void ImagerWindow::updatePolarAlignmentOverlay(double azError, double altError) {
	if (m_polarAlignWidget) {
		m_polarAlignWidget->setErrors(altError, azError);
		if (m_polarAlignWidget->isVisible())  {
			togglePolarAlignmentOverlay(true);
		}
	}
}

void ImagerWindow::showPolarAlignmentOverlayMarker(bool show) {
	if (m_polarAlignWidget) {
		m_polarAlignWidget->setMarkerVisible(show);
	}
}

void ImagerWindow::setPolarAlignmentOverlayWarning(bool show) {
	if (m_polarAlignWidget) {
		m_polarAlignWidget->setWarning(show);
	}
}

void ImagerWindow::onTelescopeSubTabChanged(int subTabIndex) {
	if (m_tools_tabbar->currentIndex() == TELESCOPE_TAB) {
		// Get the nested tab widget
		QTabWidget* telescopeTabbar = qobject_cast<QTabWidget*>(sender());
		if (telescopeTabbar) {
			bool showPolarOverlay = (telescopeTabbar->tabText(subTabIndex) == "Polar align");
			togglePolarAlignmentOverlay(showPolarOverlay);
		}
	}
}
