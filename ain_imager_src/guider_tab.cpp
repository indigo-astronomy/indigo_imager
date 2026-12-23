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

#include "imagerwindow.h"
#include "propertycache.h"
#include "conf.h"
#include <balancebar.h>
#include <QShortcut>

#include <image_preview_lut.h>

void write_conf();

void ImagerWindow::create_guider_tab(QFrame *guider_frame) {
	QGridLayout *guider_frame_layout = new QGridLayout();
	guider_frame_layout->setAlignment(Qt::AlignTop);
	guider_frame_layout->setColumnStretch(0, 1);
	guider_frame_layout->setColumnStretch(1, 3);

	guider_frame->setLayout(guider_frame_layout);
	guider_frame->setFrameShape(QFrame::StyledPanel);
	guider_frame->setMinimumWidth(TOOLBAR_MIN_WIDTH);
	guider_frame->setContentsMargins(0, 0, 0, 0);

	int row = 0;
	m_agent_guider_select = new QComboBox();
	guider_frame_layout->addWidget(m_agent_guider_select, row, 0, 1, 2);
	connect(m_agent_guider_select, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &ImagerWindow::on_guider_agent_selected);

	// camera selection
	row++;
	QLabel *label = new QLabel("Camera:");
	label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	guider_frame_layout->addWidget(label, row, 0);
	m_guider_camera_select = new QComboBox();
	guider_frame_layout->addWidget(m_guider_camera_select, row, 1);
	connect(m_guider_camera_select, QOverload<int>::of(&QComboBox::activated), this, &ImagerWindow::on_guider_camera_selected);

	// Filter wheel selection
	row++;
	label = new QLabel("Guider:");
	label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	guider_frame_layout->addWidget(label, row, 0);
	m_guider_select = new QComboBox();
	guider_frame_layout->addWidget(m_guider_select, row, 1);
	connect(m_guider_select, QOverload<int>::of(&QComboBox::activated), this, &ImagerWindow::on_guider_selected);

	row++;
	QSpacerItem *spacer = new QSpacerItem(1, 5, QSizePolicy::Expanding, QSizePolicy::Fixed);
	guider_frame_layout->addItem(spacer, row, 0);

	row++;
	QWidget *toolbar = new QWidget;
	QHBoxLayout *toolbox = new QHBoxLayout(toolbar);
	toolbar->setContentsMargins(1,1,1,1);
	toolbox->setContentsMargins(1,1,1,1);
	guider_frame_layout->addWidget(toolbar, row, 0, 1, 2);

	m_guider_preview_button = new QPushButton("Preview");
	m_guider_preview_button->setStyleSheet("min-width: 30px");
	m_guider_preview_button->setIcon(QIcon(":resource/play.png"));
	toolbox->addWidget(m_guider_preview_button);
	connect(m_guider_preview_button, &QPushButton::clicked, this, &ImagerWindow::on_guider_preview_start_stop);

	m_guider_calibrate_button = new QPushButton("Calibrate");
	m_guider_calibrate_button->setStyleSheet("min-width: 30px");
	m_guider_calibrate_button->setIcon(QIcon(":resource/calibrate.png"));
	toolbox->addWidget(m_guider_calibrate_button);
	connect(m_guider_calibrate_button , &QPushButton::clicked, this, &ImagerWindow::on_guider_calibrate_start_stop);

	m_guider_guide_button = new QPushButton("Guide");
	m_guider_guide_button->setStyleSheet("min-width: 30px");
	m_guider_guide_button->setIcon(QIcon(":resource/guide.png"));
	toolbox->addWidget(m_guider_guide_button);
	connect(m_guider_guide_button, &QPushButton::clicked, this, &ImagerWindow::on_guider_guide_start_stop);

	m_guider_stop_button = new QPushButton("Stop");
	m_guider_stop_button->setStyleSheet("min-width: 30px");
	m_guider_stop_button->setIcon(QIcon(":resource/stop.png"));
	toolbox->addWidget(m_guider_stop_button);
	connect(m_guider_stop_button, &QPushButton::clicked, this, &ImagerWindow::on_guider_stop);

	row++;
	spacer = new QSpacerItem(1, 5, QSizePolicy::Expanding, QSizePolicy::Fixed);
	guider_frame_layout->addItem(spacer, row, 0);

	row++;
	// Tools tabbar
	QTabWidget *guider_tabbar = new QTabWidget;
	guider_frame_layout->addWidget(guider_tabbar, row, 0, 1, 2);

	QFrame *stats_frame = new QFrame();
	guider_tabbar->addTab(stats_frame, "Statistics");

	QGridLayout *stats_frame_layout = new QGridLayout();
	stats_frame_layout->setAlignment(Qt::AlignTop);
	stats_frame->setLayout(stats_frame_layout);
	stats_frame->setFrameShape(QFrame::StyledPanel);
	//stats_frame->setMinimumWidth(CAMERA_FRAME_MIN_WIDTH);
	stats_frame->setContentsMargins(0, 0, 0, 0);

	int stats_row = 0;
	m_guider_graph_label = new QLabel();
	m_guider_graph_label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	stats_frame_layout->addWidget(m_guider_graph_label, stats_row, 0);
	// Graph/Target selector, at the right of the graph label.
	m_guider_plot_select = new QComboBox();
	m_guider_plot_select->addItem("Graph");
	m_guider_plot_select->addItem("Target");
	m_guider_plot_select->addItem("Both");
	m_guider_plot_select->setToolTip("Display the guider drift as a line graph, a polar target plot, or both side by side");
	m_guider_plot_select->setCurrentIndex(conf.guider_plot_mode);
	stats_frame_layout->addWidget(m_guider_plot_select, stats_row, 1, Qt::AlignRight);
	connect(m_guider_plot_select, QOverload<int>::of(&QComboBox::activated), this, &ImagerWindow::on_guider_target_plot_changed);

	stats_row++;
	m_guider_graph = new FocusGraph();
	m_guider_graph->set_yaxis_range(-6, 6);
	m_guider_graph->setPlotMargins(22, m_guider_graph->marginTop(),
	                               m_guider_graph->marginRight(), m_guider_graph->marginBottom());

	m_guider_graph->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

	// Polar target plot.
	m_guider_target = new SimplePlot(SimplePlot::Target);
	m_guider_target->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	SimpleTarget *guider_target = m_guider_target->target();
	// Fixed range; the radius and unit are set per display mode in
	// select_guider_data() (6 px / 6" for drift, 1.5 s for pulses).
	guider_target->setAutoScale(false);
	guider_target->setRadius(6.0);
	guider_target->setRingCount(3);
	guider_target->setHistorySize(0);
	guider_target->setAxisLabels("RA", "Dec");
	guider_target->setUnit(" px");

	// Target + graph share a horizontal row. In Graph/Target mode one is hidden
	// and the other fills the row; in Both mode the target is squared (width =
	// height) on the left and the graph fills the remaining width on the right.
	// update_guider_display_mode() controls visibility/sizing.
	m_guider_plot_container = new QWidget();
	QHBoxLayout *plot_layout = new QHBoxLayout(m_guider_plot_container);
	plot_layout->setContentsMargins(0, 0, 0, 0);
	plot_layout->setSpacing(4);
	plot_layout->addWidget(m_guider_target, 0);
	plot_layout->addWidget(m_guider_graph, 1);
	// Fixed height: the graphs do not scale vertically, so the stats labels stay
	// right below them (extra space goes to the bottom via the top-aligned grid).
	m_guider_plot_container->setFixedHeight(225);
	m_guider_plot_container->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	stats_frame_layout->addWidget(m_guider_plot_container, stats_row, 0, 1, 2);

	stats_row++;
	label = new QLabel("Drift RA / Dec:");
	stats_frame_layout->addWidget(label, stats_row, 0);
	m_guider_rd_drift_label = new QLabel();
	m_guider_rd_drift_label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	stats_frame_layout->addWidget(m_guider_rd_drift_label, stats_row, 1);

	stats_row++;
	label = new QLabel("Drift X / Y:");
	stats_frame_layout->addWidget(label, stats_row, 0);
	m_guider_xy_drift_label = new QLabel();
	m_guider_xy_drift_label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	stats_frame_layout->addWidget(m_guider_xy_drift_label, stats_row, 1);

	stats_row++;
	label = new QLabel("Correction RA / Dec:");
	stats_frame_layout->addWidget(label, stats_row, 0);
	m_guider_pulse_label = new QLabel();
	m_guider_pulse_label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	stats_frame_layout->addWidget(m_guider_pulse_label, stats_row, 1);

	stats_row++;
	label = new QLabel("RMSE RA / Dec:");
	stats_frame_layout->addWidget(label, stats_row, 0);

	QWidget *rmse_container = new QWidget();
	QHBoxLayout *rmse_layout = new QHBoxLayout(rmse_container);
	rmse_layout->setContentsMargins(0, 0, 0, 0);
	rmse_layout->setSpacing(0);
	m_guider_rmse_label = new QLabel();
	m_guider_rmse_label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	m_guider_rmse_mode_label = new QLabel();
	rmse_layout->addWidget(m_guider_rmse_label);
	rmse_layout->addSpacing(10);
	rmse_layout->addWidget(m_guider_rmse_mode_label);
	rmse_layout->addStretch(1);
	stats_frame_layout->addWidget(rmse_container, stats_row, 1);

	stats_row++;
	label = new QLabel("Response RA:");
	stats_frame_layout->addWidget(label, stats_row, 0);

	QWidget *corr_response_ra_container = new QWidget();
	QHBoxLayout *corr_response_ra_layout = new QHBoxLayout(corr_response_ra_container);
	corr_response_ra_layout->setContentsMargins(0, 0, 0, 0);
	corr_response_ra_layout->setSpacing(6);
	m_guider_corr_response_ra_label = new QLabel();
	m_guider_corr_response_ra_label->setFixedWidth(50);
	m_guider_corr_response_ra_label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	m_guider_corr_response_ra_bar = new BalanceBar(BalanceBar::Style::GradientSoft);
	m_guider_corr_response_ra_bar->setFixedWidth(140);
	m_guider_corr_response_ra_bar->setFixedHeight(16);
	corr_response_ra_layout->addWidget(m_guider_corr_response_ra_label);
	corr_response_ra_layout->addWidget(m_guider_corr_response_ra_bar);
	corr_response_ra_layout->addStretch(1);
	stats_frame_layout->addWidget(corr_response_ra_container, stats_row, 1);

	stats_row++;
	label = new QLabel("Response Dec:");
	stats_frame_layout->addWidget(label, stats_row, 0);

	QWidget *corr_response_dec_container = new QWidget();
	QHBoxLayout *corr_response_dec_layout = new QHBoxLayout(corr_response_dec_container);
	corr_response_dec_layout->setContentsMargins(0, 0, 0, 0);
	corr_response_dec_layout->setSpacing(6);
	m_guider_corr_response_dec_label = new QLabel();
	m_guider_corr_response_dec_label->setFixedWidth(50);
	m_guider_corr_response_dec_label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	m_guider_corr_response_dec_bar = new BalanceBar(BalanceBar::Style::GradientSoft);
	m_guider_corr_response_dec_bar->setFixedWidth(140);
	m_guider_corr_response_dec_bar->setFixedHeight(16);
	corr_response_dec_layout->addWidget(m_guider_corr_response_dec_label);
	corr_response_dec_layout->addWidget(m_guider_corr_response_dec_bar);
	corr_response_dec_layout->addStretch(1);
	stats_frame_layout->addWidget(corr_response_dec_container, stats_row, 1);

	m_guider_corr_response_ra_bar->setValue(0, false);
	m_guider_corr_response_dec_bar->setValue(0, false);
	m_guider_corr_response_ra_bar->hide();
	m_guider_corr_response_dec_bar->hide();
	m_guider_corr_response_ra_label->setMinimumWidth(50);
	m_guider_corr_response_ra_label->setMaximumWidth(QWIDGETSIZE_MAX);
	m_guider_corr_response_dec_label->setMinimumWidth(50);
	m_guider_corr_response_dec_label->setMaximumWidth(QWIDGETSIZE_MAX);
	m_guider_corr_response_ra_label->setText("");
	m_guider_corr_response_dec_label->setText("");
	m_guider_corr_response_ra_label->setToolTip("");
	m_guider_corr_response_dec_label->setToolTip("");

	QFrame *settings_frame = new QFrame;
	guider_tabbar->addTab(settings_frame, "Settings");

	QGridLayout *settings_frame_layout = new QGridLayout();
	settings_frame_layout->setAlignment(Qt::AlignTop);
	settings_frame->setLayout(settings_frame_layout);
	settings_frame->setFrameShape(QFrame::StyledPanel);
	settings_frame->setContentsMargins(0, 0, 0, 0);

	int settings_row = -1;

	settings_row++;
	label = new QLabel("Exposure:");
	label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	settings_frame_layout->addWidget(label, settings_row, 0, 1, 4);
	// exposure time
	settings_row++;
	label = new QLabel("Exposure time (s):");
	settings_frame_layout->addWidget(label, settings_row, 0, 1, 3);
	m_guider_exposure = new QDoubleSpinBox();
	m_guider_exposure->setDecimals(3);
	m_guider_exposure->setMaximum(100000);
	m_guider_exposure->setMinimum(0);
	m_guider_exposure->setValue(0);
	settings_frame_layout->addWidget(m_guider_exposure, settings_row, 3);
	connect(m_guider_exposure, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_exposure_changed);

	// exposure delay
	settings_row++;
	label = new QLabel("Exposure delay (s):");
	settings_frame_layout->addWidget(label, settings_row, 0, 1, 3);
	m_guider_delay = new QDoubleSpinBox();
	m_guider_delay->setDecimals(3);
	m_guider_delay->setMaximum(100000);
	m_guider_delay->setMinimum(0);
	m_guider_delay->setValue(0);
	settings_frame_layout->addWidget(m_guider_delay, settings_row, 3);
	connect(m_guider_delay, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_exposure_changed);


	settings_row++;
	spacer = new QSpacerItem(1, 5, QSizePolicy::Expanding, QSizePolicy::Maximum);
	settings_frame_layout->addItem(spacer, settings_row, 0);

	settings_row++;
	label = new QLabel("Guiding:");
	label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	settings_frame_layout->addWidget(label, settings_row, 0, 1, 4);

	// Drift detection
	settings_row++;
	label = new QLabel("Drift Detection:");
	//label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	settings_frame_layout->addWidget(label, settings_row, 0, 1, 2);
	m_detection_mode_select = new QComboBox();
	settings_frame_layout->addWidget(m_detection_mode_select, settings_row, 2, 1, 2);
	connect(m_detection_mode_select, QOverload<int>::of(&QComboBox::activated), this, &ImagerWindow::on_detection_mode_selected);

	settings_row++;
	label = new QLabel("Dec Guiding:");
	//label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	settings_frame_layout->addWidget(label, settings_row, 0, 1, 2);
	m_dec_guiding_select = new QComboBox();
	settings_frame_layout->addWidget(m_dec_guiding_select, settings_row, 2, 1, 2);
	connect(m_dec_guiding_select, QOverload<int>::of(&QComboBox::activated), this, &ImagerWindow::on_dec_guiding_selected);

	settings_row++;
	m_guider_reverse_dec_cbox = new QCheckBox("Reverse Dec speed after meridian flip");
	m_guider_reverse_dec_cbox->setToolTip("Some mounts require reversed Declination speed after meridian flip to guide correctly, others do not");
	m_guider_reverse_dec_cbox->setEnabled(false);
	settings_frame_layout->addWidget(m_guider_reverse_dec_cbox, settings_row, 0, 1, 4);
	connect(m_guider_reverse_dec_cbox, &QCheckBox::clicked, this, &ImagerWindow::on_guider_reverse_dec_changed);

	settings_row++;
	spacer = new QSpacerItem(1, 10, QSizePolicy::Expanding, QSizePolicy::Maximum);
	settings_frame_layout->addItem(spacer, settings_row, 0);

	//settings_row++;
	//label = new QLabel("Selection:");
	//label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	//settings_frame_layout->addWidget(label, settings_row, 0, 1, 4);

	// Star Selection
	settings_row++;
	label = new QLabel("Star selection X / Y:");
	settings_frame_layout->addWidget(label, settings_row, 0, 1, 2);
	m_guide_star_x = new QDoubleSpinBox();
	m_guide_star_x->setMaximum(100000);
	m_guide_star_x->setMinimum(0);
	m_guide_star_x->setValue(0);
	settings_frame_layout->addWidget(m_guide_star_x , settings_row, 2);
	connect(m_guide_star_x, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_guider_selection_changed);

	m_guide_star_y = new QDoubleSpinBox();
	m_guide_star_y->setMaximum(100000);
	m_guide_star_y->setMinimum(0);
	m_guide_star_y->setValue(0);
	settings_frame_layout->addWidget(m_guide_star_y, settings_row, 3);
	connect(m_guide_star_y, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_guider_selection_changed);

	settings_row++;
	label = new QLabel("Selection radius (px):");
	settings_frame_layout->addWidget(label, settings_row, 0, 1, 3);
	m_guide_star_radius = new QSpinBox();
	m_guide_star_radius->setMaximum(100000);
	m_guide_star_radius->setMinimum(0);
	m_guide_star_radius->setValue(0);
	settings_frame_layout->addWidget(m_guide_star_radius, settings_row, 3);
	connect(m_guide_star_radius, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_selection_radius_changed);

	settings_row++;
	label = new QLabel("Star count:");
	settings_frame_layout->addWidget(label, settings_row, 0, 1, 3);
	m_guide_star_count = new QSpinBox();
	m_guide_star_count->setMaximum(100);
	m_guide_star_count->setMinimum(1);
	m_guide_star_count->setValue(1);
	settings_frame_layout->addWidget(m_guide_star_count, settings_row, 3);
	connect(m_guide_star_count, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_selection_star_count_changed);

	settings_row++;
	spacer = new QSpacerItem(1, 5, QSizePolicy::Expanding, QSizePolicy::Maximum);
	settings_frame_layout->addItem(spacer, settings_row, 0);

	settings_row++;
	QPushButton *button = new QPushButton("Clear star selection");
	button->setStyleSheet("min-width: 30px");
	button->setToolTip("Keyboard shortcut: Ctrl+Backspace");
	settings_frame_layout->addWidget(button, settings_row, 0, 1, 4);

	button->setObjectName("GuiderClearSelection");
	connect(button, &QPushButton::clicked, this, &ImagerWindow::on_guider_clear_selection);
	QShortcut *shortcut = new QShortcut(QKeySequence("Ctrl+Backspace"), this);
	connect(shortcut, &QShortcut::activated, this, [this](){this->on_guider_clear_selection(true);});

	settings_row++;
	spacer = new QSpacerItem(1, 5, QSizePolicy::Expanding, QSizePolicy::Maximum);
	settings_frame_layout->addItem(spacer, settings_row, 0);

	settings_row++;
	label = new QLabel("Edge Clipping (Donuts) (px):");
	settings_frame_layout->addWidget(label, settings_row, 0, 1, 3);
	m_guide_edge_clipping = new QSpinBox();
	m_guide_edge_clipping->setMaximum(100000);
	m_guide_edge_clipping->setMinimum(0);
	m_guide_edge_clipping->setValue(0);
	m_guide_edge_clipping->setEnabled(false);
	settings_frame_layout->addWidget(m_guide_edge_clipping, settings_row, 3);
	connect(m_guide_edge_clipping, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_edge_clipping_changed);

	// corrections tab
	QFrame *correction_frame = new QFrame;
	guider_tabbar->addTab(correction_frame, "Corrections");

	QGridLayout *correction_frame_layout = new QGridLayout();
	correction_frame_layout->setAlignment(Qt::AlignTop);
	correction_frame->setLayout(correction_frame_layout);
	correction_frame->setFrameShape(QFrame::StyledPanel);
	//stats_frame->setMinimumWidth(CAMERA_FRAME_MIN_WIDTH);
	correction_frame->setContentsMargins(0, 0, 0, 0);
	correction_frame_layout->setColumnStretch(0, 3);
	correction_frame_layout->setColumnStretch(1, 1);
	correction_frame_layout->setColumnStretch(2, 1);
	correction_frame_layout->setColumnStretch(3, 1);

	int correction_row=0;
	label = new QLabel("Correction limits:");
	label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	correction_frame_layout->addWidget(label, correction_row, 0, 1, 4);

	correction_row++;
	label = new QLabel("Min correction error (px):");
	correction_frame_layout->addWidget(label, correction_row, 0, 1, 3);
	m_guide_min_error = new QDoubleSpinBox();
	m_guide_min_error->setMaximum(100000);
	m_guide_min_error->setMinimum(0);
	m_guide_min_error->setValue(0);
	correction_frame_layout->addWidget(m_guide_min_error, correction_row, 3);
	connect(m_guide_min_error, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_pulse_changed);

	correction_row++;
	label = new QLabel("Min/Max pulse (s):");
	correction_frame_layout->addWidget(label, correction_row, 0, 1, 2);
	m_guide_min_pulse = new QDoubleSpinBox();
	m_guide_min_pulse->setDecimals(3);
	m_guide_min_pulse->setMaximum(100000);
	m_guide_min_pulse->setMinimum(0);
	m_guide_min_pulse->setValue(0);
	correction_frame_layout->addWidget(m_guide_min_pulse, correction_row, 2);
	connect(m_guide_min_pulse, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_pulse_changed);

	m_guide_max_pulse = new QDoubleSpinBox();
	m_guide_max_pulse->setDecimals(3);
	m_guide_max_pulse->setMaximum(100000);
	m_guide_max_pulse->setMinimum(0);
	m_guide_max_pulse->setValue(0);
	correction_frame_layout->addWidget(m_guide_max_pulse, correction_row, 3);
	connect(m_guide_max_pulse, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_pulse_changed);

	correction_row++;
	spacer = new QSpacerItem(1, 10, QSizePolicy::Expanding, QSizePolicy::Maximum);
	correction_frame_layout->addItem(spacer, correction_row, 0);

	// RA correction algorythm
	correction_row++;
	label = new QLabel("RA Corrections:");
	label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	correction_frame_layout->addWidget(label, correction_row, 0, 1, 4);

	correction_row++;
	label = new QLabel("Mode:");
	correction_frame_layout->addWidget(label, correction_row, 0, 1, 1);
	m_ra_correction_mode_select = new QComboBox();
	correction_frame_layout->addWidget(m_ra_correction_mode_select, correction_row, 1, 1, 3);
	connect(m_ra_correction_mode_select, QOverload<int>::of(&QComboBox::activated), this, &ImagerWindow::on_ra_correction_mode_selected);

	// Parameter 1
	correction_row++;
	m_guide_ra_param1_label = new QLabel("Aggressivness (%):");
	correction_frame_layout->addWidget(m_guide_ra_param1_label, correction_row, 0, 1, 2);

	m_pi_guide_ra_aggr = new QSpinBox();
	m_pi_guide_ra_aggr->setMaximum(100);
	m_pi_guide_ra_aggr->setMinimum(0);
	m_pi_guide_ra_aggr->setValue(0);
	correction_frame_layout->addWidget(m_pi_guide_ra_aggr, correction_row, 3);
	connect(m_pi_guide_ra_aggr, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_pi_aggressivity_changed);

	m_hyst_guide_ra_aggr = new QSpinBox();
	m_hyst_guide_ra_aggr->setMaximum(100);
	m_hyst_guide_ra_aggr->setMinimum(0);
	m_hyst_guide_ra_aggr->setValue(0);
	m_hyst_guide_ra_aggr->hide();
	correction_frame_layout->addWidget(m_hyst_guide_ra_aggr, correction_row, 3);
	connect(m_hyst_guide_ra_aggr, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_hyst_aggressivity_changed);

	m_lt_guide_ra_aggr = new QSpinBox();
	m_lt_guide_ra_aggr->setMaximum(100);
	m_lt_guide_ra_aggr->setMinimum(0);
	m_lt_guide_ra_aggr->setValue(0);
	m_lt_guide_ra_aggr->hide();
	correction_frame_layout->addWidget(m_lt_guide_ra_aggr, correction_row, 3);
	connect(m_lt_guide_ra_aggr, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_lt_aggressivity_changed);

	m_ppec_guide_reactive_gain_ra = new QSpinBox();
	m_ppec_guide_reactive_gain_ra->setMaximum(100);
	m_ppec_guide_reactive_gain_ra->setMinimum(0);
	m_ppec_guide_reactive_gain_ra->setValue(0);
	m_ppec_guide_reactive_gain_ra->hide();
	correction_frame_layout->addWidget(m_ppec_guide_reactive_gain_ra, correction_row, 2);
	connect(m_ppec_guide_reactive_gain_ra, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_ppec_changed);

	m_ppec_guide_pred_gain_ra = new QSpinBox();
	m_ppec_guide_pred_gain_ra->setMaximum(100);
	m_ppec_guide_pred_gain_ra->setMinimum(0);
	m_ppec_guide_pred_gain_ra->setValue(0);
	m_ppec_guide_pred_gain_ra->hide();
	correction_frame_layout->addWidget(m_ppec_guide_pred_gain_ra, correction_row, 3);
	connect(m_ppec_guide_pred_gain_ra, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_ppec_changed);

	/* Multi Kernel GP takes the same pair of gains as Predictive PEC. */
	m_mkgp_guide_reactive_gain_ra = new QSpinBox();
	m_mkgp_guide_reactive_gain_ra->setMaximum(100);
	m_mkgp_guide_reactive_gain_ra->setMinimum(0);
	m_mkgp_guide_reactive_gain_ra->setValue(0);
	m_mkgp_guide_reactive_gain_ra->setToolTip("Reactive gain (%)");
	m_mkgp_guide_reactive_gain_ra->hide();
	correction_frame_layout->addWidget(m_mkgp_guide_reactive_gain_ra, correction_row, 2);
	connect(m_mkgp_guide_reactive_gain_ra, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_mkgp_changed);

	m_mkgp_guide_pred_gain_ra = new QSpinBox();
	m_mkgp_guide_pred_gain_ra->setMaximum(100);
	m_mkgp_guide_pred_gain_ra->setMinimum(0);
	m_mkgp_guide_pred_gain_ra->setValue(0);
	m_mkgp_guide_pred_gain_ra->setToolTip("Prediction gain (%)");
	m_mkgp_guide_pred_gain_ra->hide();
	correction_frame_layout->addWidget(m_mkgp_guide_pred_gain_ra, correction_row, 3);
	connect(m_mkgp_guide_pred_gain_ra, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_mkgp_changed);

	// Parameter 2
	correction_row++;
	m_guide_ra_param2_label = new QLabel("Integral gain:");
	/* Two columns only - Multi Kernel GP puts a period in each of the other
	   two, the way the gains above sit side by side. */
	correction_frame_layout->addWidget(m_guide_ra_param2_label, correction_row, 0, 1, 2);

	m_pi_guide_i_gain_ra = new QDoubleSpinBox();
	m_pi_guide_i_gain_ra->setMaximum(1);
	m_pi_guide_i_gain_ra->setMinimum(0);
	m_pi_guide_i_gain_ra->setValue(0);
	correction_frame_layout->addWidget(m_pi_guide_i_gain_ra, correction_row, 3);
	connect(m_pi_guide_i_gain_ra, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_change_guider_agent_i_gain_changed);

	m_hyst_guide_hysteresis_ra = new QSpinBox();
	m_hyst_guide_hysteresis_ra->setMaximum(1);
	m_hyst_guide_hysteresis_ra->setMinimum(0);
	m_hyst_guide_hysteresis_ra->setValue(0);
	m_hyst_guide_hysteresis_ra->hide();
	correction_frame_layout->addWidget(m_hyst_guide_hysteresis_ra, correction_row, 3);
	connect(m_hyst_guide_hysteresis_ra, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_hyst_hysteresis_changed);

	m_ppec_guide_period_ra = new QSpinBox();
	m_ppec_guide_period_ra->setMaximum(2000);
	m_ppec_guide_period_ra->setMinimum(0);
	m_ppec_guide_period_ra->setValue(0);
	m_ppec_guide_period_ra->setSpecialValueText("Auto");
	m_ppec_guide_period_ra->hide();
	correction_frame_layout->addWidget(m_ppec_guide_period_ra, correction_row, 3);
	connect(m_ppec_guide_period_ra, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_ppec_changed);

	/* Multi Kernel GP models two periods, so it gets a box for each: the worm
	   period on the left, the second stage beside it. */
	m_mkgp_guide_period_ra = new QSpinBox();
	m_mkgp_guide_period_ra->setMaximum(2000);
	m_mkgp_guide_period_ra->setMinimum(0);
	m_mkgp_guide_period_ra->setValue(0);
	m_mkgp_guide_period_ra->setSpecialValueText("Auto");
	m_mkgp_guide_period_ra->setToolTip("Worm period (s), 0 = auto");
	m_mkgp_guide_period_ra->hide();
	correction_frame_layout->addWidget(m_mkgp_guide_period_ra, correction_row, 2);
	connect(m_mkgp_guide_period_ra, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_mkgp_changed);

	m_mkgp_guide_period2_ra = new QSpinBox();
	m_mkgp_guide_period2_ra->setMaximum(2000);
	m_mkgp_guide_period2_ra->setMinimum(0);
	m_mkgp_guide_period2_ra->setValue(0);
	m_mkgp_guide_period2_ra->setSpecialValueText("Auto");
	m_mkgp_guide_period2_ra->setToolTip("2nd stage period (s), 0 = auto");
	m_mkgp_guide_period2_ra->hide();
	correction_frame_layout->addWidget(m_mkgp_guide_period2_ra, correction_row, 3);
	connect(m_mkgp_guide_period2_ra, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_mkgp_changed);

	correction_row++;
	spacer = new QSpacerItem(1, 10, QSizePolicy::Expanding, QSizePolicy::Maximum);
	correction_frame_layout->addItem(spacer, correction_row, 0);

	label = new QLabel("Dec Corrections:");
	label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	correction_frame_layout->addWidget(label, correction_row, 0, 1, 4);

	correction_row++;
	label = new QLabel("Mode:");
	correction_frame_layout->addWidget(label, correction_row, 0, 1, 1);
	m_dec_correction_mode_select = new QComboBox();
	correction_frame_layout->addWidget(m_dec_correction_mode_select, correction_row, 1, 1, 3);
	connect(m_dec_correction_mode_select, QOverload<int>::of(&QComboBox::activated), this, &ImagerWindow::on_dec_correction_mode_selected);

	// Parameter 1
	correction_row++;
	m_guide_dec_param1_label = new QLabel("Aggressivness (%):");
	correction_frame_layout->addWidget(m_guide_dec_param1_label, correction_row, 0, 1, 2);

	m_pi_guide_dec_aggr = new QSpinBox();
	m_pi_guide_dec_aggr->setMaximum(100);
	m_pi_guide_dec_aggr->setMinimum(0);
	m_pi_guide_dec_aggr->setValue(0);
	correction_frame_layout->addWidget(m_pi_guide_dec_aggr, correction_row, 3);
	connect(m_pi_guide_dec_aggr, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_pi_aggressivity_changed);

	m_hyst_guide_dec_aggr = new QSpinBox();
	m_hyst_guide_dec_aggr->setMaximum(100);
	m_hyst_guide_dec_aggr->setMinimum(0);
	m_hyst_guide_dec_aggr->setValue(0);
	m_hyst_guide_dec_aggr->hide();
	correction_frame_layout->addWidget(m_hyst_guide_dec_aggr, correction_row, 3);
	connect(m_hyst_guide_dec_aggr, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_hyst_aggressivity_changed);

	m_lt_guide_dec_aggr = new QSpinBox();
	m_lt_guide_dec_aggr->setMaximum(100);
	m_lt_guide_dec_aggr->setMinimum(0);
	m_lt_guide_dec_aggr->setValue(0);
	m_lt_guide_dec_aggr->hide();
	correction_frame_layout->addWidget(m_lt_guide_dec_aggr, correction_row, 3);
	connect(m_lt_guide_dec_aggr, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_lt_aggressivity_changed);

	m_rswitch_guide_dec_aggr = new QSpinBox();
	m_rswitch_guide_dec_aggr->setMaximum(200);
	m_rswitch_guide_dec_aggr->setMinimum(0);
	m_rswitch_guide_dec_aggr->setValue(0);
	m_rswitch_guide_dec_aggr->hide();
	correction_frame_layout->addWidget(m_rswitch_guide_dec_aggr, correction_row, 3);
	connect(m_rswitch_guide_dec_aggr, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_rswitch_aggressivity_changed);

	// Parameter 2
	correction_row++;
	m_guide_dec_param2_label = new QLabel("Integral gain:");
	correction_frame_layout->addWidget(m_guide_dec_param2_label, correction_row, 0, 1, 3);

	m_pi_guide_i_gain_dec = new QDoubleSpinBox();
	m_pi_guide_i_gain_dec->setMaximum(1);
	m_pi_guide_i_gain_dec->setMinimum(0);
	m_pi_guide_i_gain_dec->setValue(0);
	correction_frame_layout->addWidget(m_pi_guide_i_gain_dec, correction_row, 3);
	connect(m_pi_guide_i_gain_dec, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_change_guider_agent_i_gain_changed);

	m_hyst_guide_hysteresis_dec = new QSpinBox();
	m_hyst_guide_hysteresis_dec->setMaximum(1);
	m_hyst_guide_hysteresis_dec->setMinimum(0);
	m_hyst_guide_hysteresis_dec->setValue(0);
	m_hyst_guide_hysteresis_dec->hide();
	correction_frame_layout->addWidget(m_hyst_guide_hysteresis_dec, correction_row, 3);
	connect(m_hyst_guide_hysteresis_dec, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_hyst_hysteresis_changed);

	m_rswitch_fast_threshild = new QDoubleSpinBox();
	m_rswitch_fast_threshild->setMaximum(20);
	m_rswitch_fast_threshild->setMinimum(0);
	m_rswitch_fast_threshild->setSingleStep(0.1);
	m_rswitch_fast_threshild->setDecimals(1);
	m_rswitch_fast_threshild->setValue(0);
	m_rswitch_fast_threshild->hide();
	correction_frame_layout->addWidget(m_rswitch_fast_threshild, correction_row, 3);
	connect(m_rswitch_fast_threshild, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_rswitch_fast_threshild_changed);

	correction_row++;
	spacer = new QSpacerItem(1, 10, QSizePolicy::Expanding, QSizePolicy::Maximum);
	correction_frame_layout->addItem(spacer, correction_row, 0);

	correction_row++;
	m_pi_i_stack_label = new QLabel("Proportional-Integral I stack (frames):");
	correction_frame_layout->addWidget(m_pi_i_stack_label, correction_row, 0, 1, 3);
	m_guide_is = new QSpinBox();
	m_guide_is->setMaximum(20);
	m_guide_is->setMinimum(0);
	m_guide_is->setValue(0);
	correction_frame_layout->addWidget(m_guide_is, correction_row, 3);
	connect(m_guide_is, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_change_guider_agent_is_changed);

	// Advanced tab
	QFrame *calibration_frame = new QFrame;
	guider_tabbar->addTab(calibration_frame, "Calibration");

	QGridLayout *calibration_frame_layout = new QGridLayout();
	calibration_frame_layout->setAlignment(Qt::AlignTop);
	calibration_frame->setLayout(calibration_frame_layout);
	calibration_frame->setFrameShape(QFrame::StyledPanel);
	//stats_frame->setMinimumWidth(CAMERA_FRAME_MIN_WIDTH);
	calibration_frame->setContentsMargins(0, 0, 0, 0);

	// Guiding pulse
	int calibration_row=0;
	label = new QLabel("Calibration process settings:");
	label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	calibration_frame_layout->addWidget(label, calibration_row, 0, 1, 4);

	calibration_row++;
	label = new QLabel("Max calibration steps:");
	calibration_frame_layout->addWidget(label, calibration_row, 0, 1, 3);
	m_guide_cal_steps = new QSpinBox();
	m_guide_cal_steps->setMaximum(50);
	m_guide_cal_steps->setMinimum(0);
	m_guide_cal_steps->setValue(0);
	calibration_frame_layout->addWidget(m_guide_cal_steps, calibration_row, 3);
	connect(m_guide_cal_steps, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_callibration_changed);

	calibration_row++;
	label = new QLabel("Min calibration drift (px):");
	calibration_frame_layout->addWidget(label, calibration_row, 0, 1, 3);
	m_guide_cal_drift = new QSpinBox();
	m_guide_cal_drift->setMaximum(100);
	m_guide_cal_drift->setMinimum(0);
	m_guide_cal_drift->setSingleStep(5);
	m_guide_cal_drift->setValue(0);
	calibration_frame_layout->addWidget(m_guide_cal_drift, calibration_row, 3);
	connect(m_guide_cal_drift, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_callibration_changed);

	calibration_row++;
	label = new QLabel("Calibration step (s):");
	calibration_frame_layout->addWidget(label, calibration_row, 0, 1, 3);
	m_guide_cal_step = new QDoubleSpinBox();
	m_guide_cal_step->setMaximum(1);
	m_guide_cal_step->setMinimum(0);
	m_guide_cal_step->setValue(0);
	calibration_frame_layout->addWidget(m_guide_cal_step, calibration_row, 3);
	connect(m_guide_cal_step, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_callibration_changed);

	calibration_row++;
	spacer = new QSpacerItem(1, 10, QSizePolicy::Expanding, QSizePolicy::Maximum);
	calibration_frame_layout->addItem(spacer, calibration_row, 0);

	calibration_row++;
	label = new QLabel("Guider calibration data:");
	label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	calibration_frame_layout->addWidget(label, calibration_row, 0, 1, 4);

	calibration_row++;
	label = new QLabel("Dec Backlash (px):");
	calibration_frame_layout->addWidget(label, calibration_row, 0, 1, 2);

	m_guider_apply_backlash_cbox = new QCheckBox("");
	m_guider_apply_backlash_cbox->setToolTip("Compensate declination backlash while guiding");
	m_guider_apply_backlash_cbox->setEnabled(false);
	calibration_frame_layout->addWidget(m_guider_apply_backlash_cbox, calibration_row, 2, Qt::AlignRight);
	connect(m_guider_apply_backlash_cbox, &QCheckBox::clicked, this, &ImagerWindow::on_guider_apply_backlash_changed);

	m_guide_dec_backlash = new QDoubleSpinBox();
	m_guide_dec_backlash->setMaximum(1);
	m_guide_dec_backlash->setMinimum(0);
	m_guide_dec_backlash->setValue(0);
	calibration_frame_layout->addWidget(m_guide_dec_backlash, calibration_row, 3);
	connect(m_guide_dec_backlash, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_callibration_changed);

	calibration_row++;
	label = new QLabel("Axis rotation angle (°):");
	calibration_frame_layout->addWidget(label, calibration_row, 0, 1, 3);
	m_guide_rotation = new QDoubleSpinBox();
	m_guide_rotation->setMaximum(1);
	m_guide_rotation->setMinimum(0);
	m_guide_rotation->setValue(0);
	calibration_frame_layout->addWidget(m_guide_rotation, calibration_row, 3);
	connect(m_guide_rotation, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_callibration_changed);

	calibration_row++;
	label = new QLabel("RA/Dec speed (px/s):");
	calibration_frame_layout->addWidget(label, calibration_row, 0, 1, 2);
	m_guide_ra_speed = new QDoubleSpinBox();
	m_guide_ra_speed->setMaximum(1);
	m_guide_ra_speed->setMinimum(0);
	m_guide_ra_speed->setValue(0);
	calibration_frame_layout->addWidget(m_guide_ra_speed, calibration_row, 2);
	connect(m_guide_ra_speed, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_callibration_changed);

	m_guide_dec_speed = new QDoubleSpinBox();
	m_guide_dec_speed->setMaximum(1);
	m_guide_dec_speed->setMinimum(0);
	m_guide_dec_speed->setValue(0);
	calibration_frame_layout->addWidget(m_guide_dec_speed, calibration_row, 3);
	connect(m_guide_dec_speed, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_guider_agent_callibration_changed);

	calibration_row++;
	spacer = new QSpacerItem(1, 10, QSizePolicy::Expanding, QSizePolicy::Maximum);
	calibration_frame_layout->addItem(spacer, calibration_row, 0);

	/* Both Predictive PEC and Multi Kernel GP learn a model - the header, the
	   progress and the reset follow whichever of the two RA is set to, and are
	   hidden for the other modes. */
	calibration_row++;
	m_guider_gp_model_header_label = new QLabel("Predictive PEC:");
	m_guider_gp_model_header_label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	calibration_frame_layout->addWidget(m_guider_gp_model_header_label, calibration_row, 0, 1, 4);

	calibration_row++;
	m_guider_gp_learning_label = new QLabel("Model 0% complete");
	calibration_frame_layout->addWidget(m_guider_gp_learning_label, calibration_row, 0, 1, 3);

	m_ppec_reset_button = new QToolButton(this);
	m_ppec_reset_button->setIcon(QIcon(":resource/delete.png"));
	m_ppec_reset_button->setToolTip("Reset learned Predictive PEC model");
	calibration_frame_layout->addWidget(m_ppec_reset_button, calibration_row, 3, Qt::AlignRight);
	connect(m_ppec_reset_button, &QToolButton::clicked, this, &ImagerWindow::on_guider_reset_ppec);

	/* The periods the model has measured - the second stage is Multi Kernel GP only. */
	calibration_row++;
	m_guider_gp_period_caption_label = new QLabel("Measured period:");
	calibration_frame_layout->addWidget(m_guider_gp_period_caption_label, calibration_row, 0, 1, 2);

	/* The state colours are backgrounds, so both periods get the same fixed
	   width - wide enough for the longest text - to read as matching boxes. */
	m_guider_gp_period_label = new QLabel("N/A");
	m_guider_gp_period_label->setToolTip("Worm period measured by the model");
	m_guider_gp_period2_label = new QLabel("N/A");
	m_guider_gp_period2_label->setToolTip("Second stage period measured by the model and its weight - the stage is gated out at 0%");
	m_guider_gp_period2_label->setVisible(false);
	for (QLabel *period_label : {m_guider_gp_period_label, m_guider_gp_period2_label}) {
		period_label->ensurePolished();
		period_label->setAlignment(Qt::AlignCenter);
		period_label->setFixedWidth(period_label->fontMetrics().horizontalAdvance("0000.0 s (100%)") + 6);
	}
	calibration_frame_layout->addWidget(m_guider_gp_period_label, calibration_row, 2, Qt::AlignCenter);
	calibration_frame_layout->addWidget(m_guider_gp_period2_label, calibration_row, 3, Qt::AlignCenter);

	/* Hidden until RA is set to one of the two models. */
	for (QWidget *gp_widget : std::initializer_list<QWidget *>{
		m_guider_gp_model_header_label, m_guider_gp_learning_label, m_ppec_reset_button,
		m_guider_gp_period_caption_label, m_guider_gp_period_label
	}) {
		gp_widget->setVisible(false);
	}

	QFrame *misc_frame = new QFrame;
	guider_tabbar->addTab(misc_frame, "Misc");

	QGridLayout *misc_frame_layout = new QGridLayout();
	misc_frame_layout->setAlignment(Qt::AlignTop);
	misc_frame->setLayout(misc_frame_layout);
	misc_frame->setFrameShape(QFrame::StyledPanel);
	misc_frame->setContentsMargins(0, 0, 0, 0);
	misc_frame_layout->setColumnStretch(0, 3);
	misc_frame_layout->setColumnStretch(1, 1);
	misc_frame_layout->setColumnStretch(2, 1);
	misc_frame_layout->setColumnStretch(3, 1);

	int misc_row = 0;
	label = new QLabel("Save bandwidth:");
	label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	misc_frame_layout->addWidget(label, misc_row, 0, 1, 4);

	misc_row++;
	label = new QLabel("Use subframe:");
	misc_frame_layout->addWidget(label, misc_row, 0, 1 ,2);
	m_guider_subframe_select = new QComboBox();
	m_guider_subframe_select->addItem("Off");
	m_guider_subframe_select->addItem("10 radii");
	m_guider_subframe_select->addItem("20 radii");
	misc_frame_layout->addWidget(m_guider_subframe_select, misc_row, 2, 1, 2);
	m_guider_subframe_select->setCurrentIndex(conf.guider_subframe);
	connect(m_guider_subframe_select, QOverload<int>::of(&QComboBox::activated), this, &ImagerWindow::on_guider_subframe_changed);

	misc_row++;
	spacer = new QSpacerItem(1, 10, QSizePolicy::Expanding, QSizePolicy::Maximum);
	misc_frame_layout->addItem(spacer, misc_row, 0);

	misc_row++;
	label = new QLabel("Camera Settings:");
	label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	misc_frame_layout->addWidget(label, misc_row, 0, 1, 4);

	misc_row++;
	label = new QLabel("Frame:");
	misc_frame_layout->addWidget(label, misc_row, 0);
	m_guider_frame_size_select = new QComboBox();
	misc_frame_layout->addWidget(m_guider_frame_size_select, misc_row, 1, 1, 3);
	connect(m_guider_frame_size_select, QOverload<int>::of(&QComboBox::activated), this, &ImagerWindow::on_guider_ccd_mode_selected);

	misc_row++;
	label = new QLabel("Gain:");
	misc_frame_layout->addWidget(label, misc_row, 0, 1, 2);
	m_guider_gain = new QSpinBox();
	m_guider_gain->setEnabled(false);
	misc_frame_layout->addWidget(m_guider_gain, misc_row, 2, 1, 2);
	connect(m_guider_gain, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_agent_guider_gain_changed);

	misc_row++;
	label = new QLabel("Offset:");
	misc_frame_layout->addWidget(label, misc_row, 0, 1, 2);
	m_guider_offset = new QSpinBox();
	m_guider_offset->setEnabled(false);
	misc_frame_layout->addWidget(m_guider_offset, misc_row, 2, 1, 2);
	connect(m_guider_offset, QOverload<int>::of(&QSpinBox::valueChanged), this, &ImagerWindow::on_agent_guider_offset_changed);

	misc_row++;
	spacer = new QSpacerItem(1, 10, QSizePolicy::Expanding, QSizePolicy::Maximum);
	misc_frame_layout->addItem(spacer, misc_row, 0);

	misc_row++;
	label = new QLabel("Guider Scope Profile:");
	label->setStyleSheet(QString("QLabel { font-weight: bold; }"));
	misc_frame_layout->addWidget(label, misc_row, 0, 1, 4);

	misc_row++;
	label = new QLabel("Focal length (cm):");
	misc_frame_layout->addWidget(label, misc_row, 0, 1, 2);
	m_guider_focal_lenght = new QDoubleSpinBox();
	m_guider_focal_lenght->setEnabled(false);
	m_guider_focal_lenght->setSpecialValueText(" ");
	misc_frame_layout->addWidget(m_guider_focal_lenght, misc_row, 2, 1, 2);
	connect(m_guider_focal_lenght, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ImagerWindow::on_agent_guider_focal_length_changed);

	// object names, the tests find the widgets by them
	m_agent_guider_select->setObjectName("GuiderAgentSelect");
	m_guider_camera_select->setObjectName("GuiderCameraSelect");
	m_guider_select->setObjectName("GuiderSelect");
	m_guider_preview_button->setObjectName("GuiderPreview");
	m_guider_calibrate_button->setObjectName("GuiderCalibrate");
	m_guider_guide_button->setObjectName("GuiderGuide");
	m_guider_stop_button->setObjectName("GuiderStop");
	m_guider_graph_label->setObjectName("GuiderGraphLabel");
	m_guider_plot_select->setObjectName("GuiderPlotSelect");
	m_guider_graph->setObjectName("GuiderGraph");
	m_guider_target->setObjectName("GuiderTarget");
	m_guider_plot_container->setObjectName("GuiderPlotContainer");
	m_guider_rd_drift_label->setObjectName("GuiderRdDriftLabel");
	m_guider_xy_drift_label->setObjectName("GuiderXyDriftLabel");
	m_guider_pulse_label->setObjectName("GuiderPulseLabel");
	m_guider_rmse_label->setObjectName("GuiderRmseLabel");
	m_guider_rmse_mode_label->setObjectName("GuiderRmseModeLabel");
	m_guider_corr_response_ra_label->setObjectName("GuiderCorrResponseRaLabel");
	m_guider_corr_response_ra_bar->setObjectName("GuiderCorrResponseRaBar");
	m_guider_corr_response_dec_label->setObjectName("GuiderCorrResponseDecLabel");
	m_guider_corr_response_dec_bar->setObjectName("GuiderCorrResponseDecBar");
	m_guider_exposure->setObjectName("GuiderExposure");
	m_guider_delay->setObjectName("GuiderDelay");
	m_detection_mode_select->setObjectName("GuiderDetectionModeSelect");
	m_dec_guiding_select->setObjectName("GuiderDecGuidingSelect");
	m_guider_reverse_dec_cbox->setObjectName("GuiderReverseDec");
	m_guide_star_x->setObjectName("GuiderStarX");
	m_guide_star_y->setObjectName("GuiderStarY");
	m_guide_star_radius->setObjectName("GuiderStarRadius");
	m_guide_star_count->setObjectName("GuiderStarCount");
	m_guide_edge_clipping->setObjectName("GuiderEdgeClipping");
	m_guide_min_error->setObjectName("GuiderMinError");
	m_guide_min_pulse->setObjectName("GuiderMinPulse");
	m_guide_max_pulse->setObjectName("GuiderMaxPulse");
	m_ra_correction_mode_select->setObjectName("GuiderRaCorrectionModeSelect");
	m_guide_ra_param1_label->setObjectName("GuiderRaParam1Label");
	m_pi_guide_ra_aggr->setObjectName("GuiderPiRaAggr");
	m_hyst_guide_ra_aggr->setObjectName("GuiderHystRaAggr");
	m_lt_guide_ra_aggr->setObjectName("GuiderLtRaAggr");
	m_ppec_guide_reactive_gain_ra->setObjectName("GuiderPpecReactiveGainRa");
	m_ppec_guide_pred_gain_ra->setObjectName("GuiderPpecPredGainRa");
	m_mkgp_guide_reactive_gain_ra->setObjectName("GuiderMkgpReactiveGainRa");
	m_mkgp_guide_pred_gain_ra->setObjectName("GuiderMkgpPredGainRa");
	m_guide_ra_param2_label->setObjectName("GuiderRaParam2Label");
	m_pi_guide_i_gain_ra->setObjectName("GuiderPiIGainRa");
	m_hyst_guide_hysteresis_ra->setObjectName("GuiderHystHysteresisRa");
	m_ppec_guide_period_ra->setObjectName("GuiderPpecPeriodRa");
	m_mkgp_guide_period_ra->setObjectName("GuiderMkgpPeriodRa");
	m_mkgp_guide_period2_ra->setObjectName("GuiderMkgpPeriod2Ra");
	m_dec_correction_mode_select->setObjectName("GuiderDecCorrectionModeSelect");
	m_guide_dec_param1_label->setObjectName("GuiderDecParam1Label");
	m_pi_guide_dec_aggr->setObjectName("GuiderPiDecAggr");
	m_hyst_guide_dec_aggr->setObjectName("GuiderHystDecAggr");
	m_lt_guide_dec_aggr->setObjectName("GuiderLtDecAggr");
	m_rswitch_guide_dec_aggr->setObjectName("GuiderRswitchDecAggr");
	m_guide_dec_param2_label->setObjectName("GuiderDecParam2Label");
	m_pi_guide_i_gain_dec->setObjectName("GuiderPiIGainDec");
	m_hyst_guide_hysteresis_dec->setObjectName("GuiderHystHysteresisDec");
	m_rswitch_fast_threshild->setObjectName("GuiderRswitchFastThreshold");
	m_pi_i_stack_label->setObjectName("GuiderPiIStackLabel");
	m_guide_is->setObjectName("GuiderIs");
	m_guide_cal_steps->setObjectName("GuiderCalSteps");
	m_guide_cal_drift->setObjectName("GuiderCalDrift");
	m_guide_cal_step->setObjectName("GuiderCalStep");
	m_guider_apply_backlash_cbox->setObjectName("GuiderApplyBacklash");
	m_guide_dec_backlash->setObjectName("GuiderDecBacklash");
	m_guide_rotation->setObjectName("GuiderRotation");
	m_guide_ra_speed->setObjectName("GuiderRaSpeed");
	m_guide_dec_speed->setObjectName("GuiderDecSpeed");
	m_guider_gp_model_header_label->setObjectName("GuiderGpModelHeaderLabel");
	m_guider_gp_learning_label->setObjectName("GuiderGpLearningLabel");
	m_ppec_reset_button->setObjectName("GuiderPpecReset");
	m_guider_gp_period_caption_label->setObjectName("GuiderGpPeriodCaptionLabel");
	m_guider_gp_period_label->setObjectName("GuiderGpPeriodLabel");
	m_guider_gp_period2_label->setObjectName("GuiderGpPeriod2Label");
	m_guider_subframe_select->setObjectName("GuiderSubframeSelect");
	m_guider_frame_size_select->setObjectName("GuiderFrameSizeSelect");
	m_guider_gain->setObjectName("GuiderGain");
	m_guider_offset->setObjectName("GuiderOffset");
	m_guider_focal_lenght->setObjectName("GuiderFocalLength");
}

void ImagerWindow::select_guider_data(guider_display_data show) {
	switch (show) {
		case SHOW_RA_DEC_DRIFT:
			m_guider_data_1 = &m_drift_data_ra;
			m_guider_data_2 = &m_drift_data_dec;
			m_guider_graph->set_yaxis_range(-6, 6);
			m_guider_graph_label->setText("Drift <font color=\"red\">RA</font> / <font color=\"#03acf0\">Dec</font> (px):");
			break;
		case SHOW_RA_DEC_S_DRIFT:
			m_guider_data_1 = &m_drift_data_ra_s;
			m_guider_data_2 = &m_drift_data_dec_s;
			m_guider_graph->set_yaxis_range(-6, 6);
			m_guider_graph_label->setText("Drift <font color=\"red\">RA</font> / <font color=\"#03acf0\">Dec</font> (arcsec):");
			break;
		case SHOW_RA_DEC_PULSE:
			m_guider_data_1 = &m_pulse_data_ra;
			m_guider_data_2 = &m_pulse_data_dec;
			m_guider_graph->set_yaxis_range(-1.5, 1.5);
			m_guider_graph_label->setText("Guiding Pulses <font color=\"red\">RA</font> / <font color=\"#03acf0\">Dec</font> (s):");
			break;
		case SHOW_X_Y_DRIFT:
			m_guider_data_1 = &m_drift_data_x;
			m_guider_data_2 = &m_drift_data_y;
			m_guider_graph->set_yaxis_range(-6, 6);
			m_guider_graph_label->setText("Drift <font color=\"red\">X</font> / <font color=\"#03acf0\">Y</font> (px):");
			break;
		default:
			m_guider_data_1 = nullptr;
			m_guider_data_2 = nullptr;
			m_guider_frame_count = 0;
	}

	if (m_guider_target) {
		SimpleTarget *t = m_guider_target->target();
		switch (show) {
			case SHOW_RA_DEC_S_DRIFT:
				t->setAxisLabels("RA", "Dec");
				t->setUnit("\"");
				t->setRadius(6.0);
				break;
			case SHOW_RA_DEC_PULSE:
				t->setAxisLabels("RA", "Dec");
				t->setUnit(" s");
				t->setRadius(1.5);
				break;
			case SHOW_X_Y_DRIFT:
				t->setAxisLabels("X", "Y");
				t->setUnit(" px");
				t->setRadius(6.0);
				break;
			case SHOW_RA_DEC_DRIFT:
			default:
				t->setAxisLabels("RA", "Dec");
				t->setUnit(" px");
				t->setRadius(6.0);
				break;
		}
	}
}

void ImagerWindow::on_guider_agent_selected(int index) {
	Q_UNUSED(index);
	m_ra_correction_mode = GUIDER_CORRECTION_UNKNOWN;
	m_dec_correction_mode = GUIDER_CORRECTION_UNKNOWN;
	// the controls are cleared in the main thread, as for a deleted property, only the request of the
	// properties of the new agent is sent from a worker
	indigo_property *property = (indigo_property*)malloc(sizeof(indigo_property));
	memset(property, 0, sizeof(indigo_property));
	get_selected_guider_agent(property->device);
	property_delete(property, nullptr);
	free(property);

	QtConcurrent::run([=]() {
		indigo_enumerate_properties(nullptr, &INDIGO_ALL_PROPERTIES);
	});
}

void ImagerWindow::on_guider_camera_selected(int index) {
	Q_UNUSED(index);
	QtConcurrent::run([=]() {
		static char selected_camera[INDIGO_NAME_SIZE], selected_agent[INDIGO_NAME_SIZE];
		QString q_camera_str = m_guider_camera_select->currentText();
		if (q_camera_str.compare("No camera") == 0) {
			strcpy(selected_camera, "NONE");
		} else {
			strncpy(selected_camera, q_camera_str.toUtf8().constData(), INDIGO_NAME_SIZE);
		}
		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s' '%s'\n", __FUNCTION__, selected_agent, selected_camera);
		static const char * items[] = { selected_camera };
		static bool values[] = { true };
		indigo_change_switch_property(nullptr, selected_agent, FILTER_CCD_LIST_PROPERTY_NAME, 1, items, values);
	});
}

void ImagerWindow::on_guider_selected(int index) {
	Q_UNUSED(index);
	QtConcurrent::run([=]() {
		static char selected_guider[INDIGO_NAME_SIZE], selected_agent[INDIGO_NAME_SIZE];
		QString q_guider_str = m_guider_select->currentText();
		if (q_guider_str.compare("No guider") == 0) {
			strcpy(selected_guider, "NONE");
		} else {
			strncpy(selected_guider, q_guider_str.toUtf8().constData(), INDIGO_NAME_SIZE);
		}
		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s' '%s'\n", __FUNCTION__, selected_agent, selected_guider);
		static const char * items[] = { selected_guider };

		static bool values[] = { true };
		indigo_change_switch_property(nullptr, selected_agent, FILTER_GUIDER_LIST_PROPERTY_NAME, 1, items, values);
	});
}

void ImagerWindow::on_guider_selection_changed(double value) {
	Q_UNUSED(value);
	//int x = m_guide_star_x->value();
	//int y = m_guide_star_y->value();
	//m_guider_viewer->moveSelection(x, y);
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];
		get_selected_guider_agent(selected_agent);
		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_star_selection(selected_agent);
	});
}

void ImagerWindow::on_guider_selection_radius_changed(int value) {
	on_guider_selection_changed((double)value);
}

void ImagerWindow::on_guider_selection_star_count_changed(int value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];
		get_selected_guider_agent(selected_agent);
		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_star_count(selected_agent);
	});
}

void ImagerWindow::on_guider_edge_clipping_changed(int value) {
	Q_UNUSED(value);
	//int x = m_guide_star_x->value();
	//int y = m_guide_star_y->value();

	//m_guider_viewer->moveSelection(x, y);
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];
		get_selected_guider_agent(selected_agent);
		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_edge_clipping(selected_agent);
	});
}

void ImagerWindow::on_guider_image_right_click(double x, double y) {
	m_guide_star_x->blockSignals(true);
	m_guide_star_x->setValue(x);
	m_guide_star_x->blockSignals(false);
	m_guide_star_y->blockSignals(true);
	m_guide_star_y->setValue(y);
	m_guide_star_y->blockSignals(false);

	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];
		get_selected_guider_agent(selected_agent);
		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_star_selection(selected_agent);
	});
}


void ImagerWindow::on_guider_preview_start_stop(bool clicked) {
	Q_UNUSED(clicked);
	QtConcurrent::run([=]() {
		indigo_debug("CALLED: %s\n", __FUNCTION__);
		static char selected_agent[INDIGO_NAME_SIZE];
		get_selected_guider_agent(selected_agent);

		indigo_property *agent_start_process = properties.get(selected_agent, AGENT_START_PROCESS_PROPERTY_NAME);
		if (agent_start_process && agent_start_process->state == INDIGO_BUSY_STATE ) {
			change_agent_abort_process_property(selected_agent);
		} else {
			set_base_agent_relations();
			setup_preview(selected_agent);
			change_ccd_upload_property(selected_agent, CCD_UPLOAD_MODE_CLIENT_ITEM_NAME);
			change_agent_start_preview_property(selected_agent);
		}
	});
}

void ImagerWindow::on_guider_calibrate_start_stop(bool clicked) {
	Q_UNUSED(clicked);
	indigo_debug("CALLED: %s\n", __FUNCTION__);

	if (conf.require_confirmation) {
		char guider_agent[INDIGO_NAME_SIZE];
		get_selected_guider_agent(guider_agent);
		indigo_property *agent_start_process = properties.get(guider_agent, AGENT_START_PROCESS_PROPERTY_NAME);
		if (agent_start_process && agent_start_process->state != INDIGO_BUSY_STATE ) {
			QMessageBox msgBox(this);
			msgBox.setWindowTitle("Guider callibration");
			msgBox.setText(QString("Guider settings will be reset, proceed with calibration?"));
			msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
			msgBox.setDefaultButton(QMessageBox::Yes);
			if (QMessageBox::No == msgBox.exec()) {
				return;
			}
		}
	}

	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];
		get_selected_guider_agent(selected_agent);

		indigo_property *agent_start_process = properties.get(selected_agent, AGENT_START_PROCESS_PROPERTY_NAME);
		if (agent_start_process && agent_start_process->state == INDIGO_BUSY_STATE ) {
			change_agent_abort_process_property(selected_agent);
		} else {
			set_base_agent_relations();
			setup_preview(selected_agent);
			change_ccd_upload_property(selected_agent, CCD_UPLOAD_MODE_CLIENT_ITEM_NAME);
			change_agent_start_calibrate_property(selected_agent);
		}
	});
}

void ImagerWindow::on_guider_reset_ppec(bool clicked) {
	Q_UNUSED(clicked);
	indigo_debug("CALLED: %s\n", __FUNCTION__);

	/* The button resets the model of the mode RA is guiding with. */
	bool mkgp = (m_ra_correction_mode == GUIDER_CORRECTION_MKGP);
	QString model = mkgp ? "Multi Kernel GP" : "Predictive PEC";

	if (conf.require_confirmation) {
		QMessageBox msgBox(this);
		msgBox.setWindowTitle(QString("Reset ") + model);
		msgBox.setText(QString("Discard the learned %1 model?").arg(model));
		msgBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
		msgBox.setDefaultButton(QMessageBox::Yes);
		if (QMessageBox::No == msgBox.exec()) {
			return;
		}
	}

	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];
		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		if (mkgp) {
			change_guider_agent_reset_mkgp(selected_agent);
		} else {
			change_guider_agent_reset_ppec(selected_agent);
		}
	});
}


void ImagerWindow::on_guider_guide_start_stop(bool clicked) {
	Q_UNUSED(clicked);
	QtConcurrent::run([=]() {
		indigo_debug("CALLED: %s\n", __FUNCTION__);
		static char selected_agent[INDIGO_NAME_SIZE];
		get_selected_guider_agent(selected_agent);

		indigo_property *agent_start_process = properties.get(selected_agent, AGENT_START_PROCESS_PROPERTY_NAME);
		if (agent_start_process && agent_start_process->state == INDIGO_BUSY_STATE ) {
			change_agent_abort_process_property(selected_agent);
		} else {
			set_base_agent_relations();
			setup_preview(selected_agent);
			change_ccd_upload_property(selected_agent, CCD_UPLOAD_MODE_CLIENT_ITEM_NAME);
			change_agent_start_guide_property(selected_agent);
		}
	});
}

void ImagerWindow::on_guider_stop(bool clicked) {
	Q_UNUSED(clicked);
	QtConcurrent::run([=]() {
		indigo_debug("CALLED: %s\n", __FUNCTION__);
		static char selected_agent[INDIGO_NAME_SIZE];
		get_selected_guider_agent(selected_agent);

		indigo_property *agent_start_process = properties.get(selected_agent, AGENT_START_PROCESS_PROPERTY_NAME);
		if (agent_start_process && agent_start_process->state == INDIGO_BUSY_STATE ) {
			change_agent_abort_process_property(selected_agent);
		}
	});
}

void ImagerWindow::on_detection_mode_selected(int index) {
	Q_UNUSED(index);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_detection_mode_property(selected_agent);
	});
}

void ImagerWindow::on_dec_guiding_selected(int index) {
	Q_UNUSED(index);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_dec_guiding_property(selected_agent);
	});
}

void ImagerWindow::on_ra_correction_mode_selected(int index) {
	Q_UNUSED(index);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_correction_mode_ra_property(selected_agent);
	});
}

void ImagerWindow::on_dec_correction_mode_selected(int index) {
	Q_UNUSED(index);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_correction_mode_dec_property(selected_agent);
	});
}

void ImagerWindow::on_guider_agent_exposure_changed(double value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_exposure(selected_agent);
	});
}


void ImagerWindow::on_guider_agent_pulse_changed(double value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_pulse_min_max(selected_agent);
	});
}

void ImagerWindow::on_guider_agent_pi_aggressivity_changed(int value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_pi_aggressivity(selected_agent);
	});
}

void ImagerWindow::on_change_guider_agent_i_gain_changed(double value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_i(selected_agent);
	});
}

void ImagerWindow::on_change_guider_agent_is_changed(int value) {
	on_change_guider_agent_i_gain_changed((double)value);
}

void ImagerWindow::on_guider_agent_hyst_aggressivity_changed(int value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_hyst_aggressivity(selected_agent);
	});
}

void ImagerWindow::on_guider_agent_lt_aggressivity_changed(int value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_lt_aggressivity(selected_agent);
	});
}

void ImagerWindow::on_guider_agent_hyst_hysteresis_changed(int value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_hyst_hysteresis(selected_agent);
	});
}

void ImagerWindow::on_guider_agent_rswitch_aggressivity_changed(int value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_rswitch_aggressivity(selected_agent);
	});
}

void ImagerWindow::on_guider_agent_rswitch_fast_threshild_changed(double value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_rswitch_fast_threshild(selected_agent);
	});
}

void ImagerWindow::on_guider_agent_ppec_changed(int value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_ppec(selected_agent);
	});
}

void ImagerWindow::on_guider_agent_mkgp_changed(int value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_mkgp(selected_agent);
	});
}

void ImagerWindow::on_guider_agent_callibration_changed(double value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_callibration(selected_agent);
	});
}

void ImagerWindow::on_guider_reverse_dec_changed(int state) {
	Q_UNUSED(state);
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_reverse_dec(selected_agent);
	});
}

void ImagerWindow::on_guider_apply_backlash_changed(int state) {
	Q_UNUSED(state);
	QtConcurrent::run([=]() {
		char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_apply_dec_backlash(selected_agent);
	});
}

void ImagerWindow::on_guider_subframe_changed(int index) {
	conf.guider_subframe = index;
	write_conf();
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_guider_agent_subframe(selected_agent);
	});
}

void ImagerWindow::on_guider_clear_selection(bool clicked) {
	Q_UNUSED(clicked);
	QtConcurrent::run([=]() {
		indigo_debug("CALLED: %s\n", __FUNCTION__);
		static char selected_agent[INDIGO_NAME_SIZE];
		get_selected_guider_agent(selected_agent);

		clear_guider_agent_star_selection(selected_agent);
	});
}

void ImagerWindow::on_guider_ccd_mode_selected(int index) {
	Q_UNUSED(index);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[MODE CHANGE SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_ccd_mode_property(selected_agent, m_guider_frame_size_select);
	});
}

void ImagerWindow::on_agent_guider_gain_changed(int value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_agent_gain_property(selected_agent, m_guider_gain);
	});
}

void ImagerWindow::on_agent_guider_offset_changed(int value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_agent_offset_property(selected_agent, m_guider_offset);
	});
}

void ImagerWindow::on_agent_guider_focal_length_changed(int value) {
	Q_UNUSED(value);
	QtConcurrent::run([=]() {
		static char selected_agent[INDIGO_NAME_SIZE];

		get_selected_guider_agent(selected_agent);

		indigo_debug("[SELECTED] %s '%s'\n", __FUNCTION__, selected_agent);
		change_agent_lens_profile_property(selected_agent, m_guider_focal_lenght);
	});
}

void ImagerWindow::reset_guider_data() {
	m_guider_frame_count = 0;
	m_drift_data_ra.clear();
	m_drift_data_dec.clear();
	m_drift_data_ra_s.clear();
	m_drift_data_dec_s.clear();
	m_pulse_data_ra.clear();
	m_pulse_data_dec.clear();
	m_drift_data_x.clear();
	m_drift_data_y.clear();
	m_dither_data.clear();
	redraw_guider_data();
}

void ImagerWindow::redraw_guider_data() {
	if (!m_guider_data_1 || !m_guider_data_2) return;
	const int mode = conf.guider_plot_mode;
	if (mode == 1 || mode == 2) {  // Target or Both
		m_guider_target->target()->setData(*m_guider_data_1, *m_guider_data_2);
	}
	if (mode == 0 || mode == 2) {  // Graph or Both
		const int max_points = (mode == 2) ? GUIDER_GRAPH_BOTH_POINTS : GUIDER_MAX_DATA_POINTS;
		const int size = m_guider_data_1->size();
		if (size > max_points) {
			const int from = size - max_points;
			m_guider_graph->redraw_data2(m_guider_data_1->mid(from), m_guider_data_2->mid(from), m_dither_data.mid(from));
		} else {
			m_guider_graph->redraw_data2(*m_guider_data_1, *m_guider_data_2, m_dither_data);
		}
	}
}

void ImagerWindow::update_guider_display_mode() {
	const int mode = conf.guider_plot_mode;
	const bool show_graph = (mode == 0 || mode == 2);
	const bool show_target = (mode == 1 || mode == 2);
	m_guider_graph->setVisible(show_graph);
	m_guider_target->setVisible(show_target);
	// Half the vertical grid lines in Both mode (narrower graph).
	m_guider_graph->xAxis->setAutoTickCount(mode == 2 ? 4 : 5);
	QBoxLayout *lay = qobject_cast<QBoxLayout *>(m_guider_plot_container->layout());
	if (mode == 2) {
		// Both: the (square) target is 2/3 of the single height; the graph is the
		// target height plus its bottom margin (room for the x-axis caption), and
		// the container shrinks to fit the graphs (no empty space).
		int side = 250 * 2 / 3;
		int graph_h = side + m_guider_graph->marginBottom() / 2;
		m_guider_target->setFixedSize(side, side);
		m_guider_graph->setFixedHeight(graph_h);
		m_guider_plot_container->setFixedHeight(graph_h);
		if (lay) {
			lay->setAlignment(m_guider_target, Qt::AlignVCenter);
			lay->setAlignment(m_guider_graph, Qt::AlignVCenter);
		}
	} else {
		// Single view: full height, fills the whole width.
		m_guider_plot_container->setFixedHeight(225);
		m_guider_target->setMinimumSize(0, 0);
		m_guider_target->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
		m_guider_graph->setMinimumHeight(0);
		m_guider_graph->setMaximumHeight(QWIDGETSIZE_MAX);
		if (lay) {
			lay->setAlignment(m_guider_target, Qt::Alignment());
			lay->setAlignment(m_guider_graph, Qt::Alignment());
		}
	}
}

void ImagerWindow::on_guider_target_plot_changed(int index) {
	conf.guider_plot_mode = index;
	update_guider_display_mode();
	redraw_guider_data();
	write_conf();
	indigo_debug("%s\n", __FUNCTION__);
}
