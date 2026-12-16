// Copyright (c) 2019 Rumen G.Bogdanovski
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

#include <QFile>
#include <QDir>
#include <QStandardPaths>
#include <QTextStream>
#include <QVersionNumber>
#include <QFontDatabase>

#ifdef INDIGO_WINDOWS
#include <QTimer>
#include <windows.h>
#else
#include <QSocketNotifier>
#include <signal.h>
#include <unistd.h>
#endif

#include "imagerwindow.h"
#include "version.h"
#include <conf.h>

conf_t conf;
char config_path[PATH_LEN];

#ifndef INDIGO_WINDOWS
int sigpipe_fd[2];
int sigint_fd[2];

void handle_sigint(int) {
	char a = 1;
	write(sigint_fd[1], &a, sizeof(a));
}

void handle_sigpipe(int) {
	char a = 1;
	write(sigpipe_fd[1], &a, sizeof(a));
}
#else
void write_conf();

BOOL WINAPI console_handler(DWORD signal) {
	if (signal == CTRL_C_EVENT) {
		write_conf();
		indigo_debug("Configuration saved. Exiting...");
		QTimer::singleShot(0, qApp, &QCoreApplication::quit);
		return TRUE;
	}
	return FALSE;
}
#endif

void write_conf() {
	char filename[PATH_LEN];
	snprintf(filename, PATH_LEN, "%s/%s", config_path, CONFIG_FILENAME);
	FILE * file= fopen(filename, "wb");
	if (file != nullptr) {
		fwrite(&conf, sizeof(conf), 1, file);
		fclose(file);
	}
}

void read_conf() {
	char filename[PATH_LEN];
	snprintf(filename, PATH_LEN, "%s/%s", config_path, CONFIG_FILENAME);
	FILE * file= fopen(filename, "rb");
	if (file != nullptr) {
		fread(&conf, sizeof(conf), 1, file);
		fclose(file);
	}
}

int main(int argc, char *argv[]) {
	indigo_main_argv = (const char**)argv;
	indigo_main_argc = argc;

	// create config path if it does not exist
	QDir dir("");
	dir.mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation));
	strncpy(config_path, QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation).toUtf8().constData(), PATH_LEN);

	memset(&conf,0,sizeof(conf_t));
	conf.blobs_enabled = true;
	conf.auto_connect = true;
	conf.indigo_use_host_suffix = true;
	conf.use_state_icons = false;
	conf.use_system_locale = false;
	conf.indigo_log_level = INDIGO_LOG_INFO;
	conf.preview_stretch_level = STRETCH_NORMAL;
	conf.preview_color_balance = CB_AUTO;
	conf.guider_stretch_level = STRETCH_MODERATE;
	conf.guider_color_balance = CB_AUTO;
	conf.antialiasing_enabled = false;
	conf.guider_antialiasing_enabled = false;
	conf.focus_mode = 0;
	conf.__unused_use_previews = 0;
	conf.guider_subframe = 0;
	conf.focuser_subframe = 0;
	conf.focuser_display = SHOW_HFD;
	conf.guider_display = SHOW_RA_DEC_DRIFT;
	conf.guider_rmse_display = SHOW_RMSE_SESSION;
	conf.guider_plot_mode = 0;   // Graph
	conf.guider_save_log = false;
	conf.indigo_save_log = false;
	conf.save_noname_images = false;
	conf.data_dir_prefix[0] = '\0';
	// Default filename template (placeholders like %o, %-D, %F, %C etc.).
	// Note: %nI and %M are always appended by the application as "_idx%3I_%M".
	strncpy(conf.filename_template, DEFAULT_FILENAME_TEMPLATE, INDIGO_VALUE_SIZE);
	conf.window_width = 0;
	conf.window_height = 0;
	conf.restore_window_size = true;
	conf.imager_show_reference = false;
	conf.sound_notification_level = AIN_OK_SOUND;
	conf.save_images_on_server = false;
	conf.keep_images_on_server = false;
	conf.statistics_enabled = false;
	conf.preview_bayer_pattern = 0;
	conf.require_confirmation = false;
	conf.compact_window_layout = false;
	conf.preview_mode = NO_PREVIEWS;
	conf.live_stacking_enabled = false;
	conf.scheduler_enabled = false;
	conf.scheduler_tasks_by_state = false;
	read_conf();
	// If filename_template was not saved in an older config, restore the default
	if (conf.filename_template[0] == '\0') {
		strncpy(conf.filename_template, DEFAULT_FILENAME_TEMPLATE, INDIGO_VALUE_SIZE);
	}
	conf.blobs_enabled = true; // Always enable BLOBs remove option from UI

	if (!conf.use_system_locale) qunsetenv("LC_NUMERIC");

#ifndef INDIGO_WINDOWS
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-q") || !strcmp(argv[i], "--quiet")) {
			freopen("/dev/null","a+", stderr);
			i++;
		}
	}
#endif

	indigo_set_log_level(conf.indigo_log_level);

	/* This shall be set only before connecting */
	indigo_use_host_suffix = conf.indigo_use_host_suffix;

	for (int i = 1; i < argc; i++) {
		if ((!strcmp(argv[i], "-T") || !strcmp(argv[i], "--master-token")) && i < argc - 1) {
			indigo_set_master_token(indigo_string_to_token(argv[i + 1]));
			i++;
		} else if ((!strcmp(argv[i], "-a") || !strcmp(argv[i], "--acl-file")) && i < argc - 1) {
			indigo_load_device_tokens_from_file(argv[i + 1]);
			i++;
		}
	}

	QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
	QApplication app(argc, argv);

#ifdef Q_OS_MACOS
	QApplication::setStyle("Fusion");
#endif

	int id = QFontDatabase::addApplicationFont(":/fonts/Hack-Regular.ttf");
	QFontDatabase::addApplicationFont(":/fonts/Hack-Bold.ttf");
	QFontDatabase::addApplicationFont(":/fonts/Hack-Italic.ttf");
	QFontDatabase::addApplicationFont(":/fonts/Hack-BoldItalic.ttf");
	if (id != -1) {
		QStringList families = QFontDatabase::applicationFontFamilies(id);
		if (!families.isEmpty()) {
			QString monoFamily = families.at(0);
			QFont::insertSubstitution("monospace", monoFamily);
		}
	} else {
		indigo_error("Failed to load embedded Hack Mono font, using system default.");
	}

	id = QFontDatabase::addApplicationFont(":/fonts/DejaVuSans.ttf");
	QFontDatabase::addApplicationFont(":/fonts/DejaVuSans-Bold.ttf");
	QFontDatabase::addApplicationFont(":/fonts/DejaVuSans-Oblique.ttf");
	QFontDatabase::addApplicationFont(":/fonts/DejaVuSans-BoldOblique.ttf");
	QFontDatabase::addApplicationFont(":/fonts/DejaVuSans-ExtraLight.ttf");
	if (id != -1) {
		QString family = QFontDatabase::applicationFontFamilies(id).at(0);
#ifdef Q_OS_MACOS
		QFont font = QFont(family, 13, QFont::Light);
#else
		QFont font = QFont(family, 10, QFont::Medium);
#endif
		font.setKerning(false);
		app.setFont(font);
	} else {
		indigo_error("Failed to load embedded DejaVu Sans font, using system default.");
#ifdef Q_OS_MACOS
		QFont font("SansSerif", 12, QFont::Light);
#else
		QFont font("SansSerif", 10, QFont::Medium);
#endif
		font.setStyleHint(QFont::SansSerif);
		font.setKerning(false);
		app.setFont(font);
	}

	QVersionNumber running_version = QVersionNumber::fromString(qVersion());
	QVersionNumber threshod_version(5, 13, 0);
	QString qss_resource(":qdarkstyle/style.qss");
	if (running_version >= threshod_version) {
		qss_resource = ":qdarkstyle/style-5.13.qss";
	}
	QFile f(qss_resource);
	f.open(QFile::ReadOnly | QFile::Text);
	QTextStream ts(&f);
	app.setStyleSheet(ts.readAll());
	f.close();

	ImagerWindow imager_window;
	imager_window.show();

#ifndef INDIGO_WINDOWS
	// Handle SIGPIPE on Unix-like systems to prevent application crash
	if (pipe(sigpipe_fd)) {
		indigo_error("Couldn't create pipe for SIGPIPE");
	}
	struct sigaction sa_pipe;
	sa_pipe.sa_handler = handle_sigpipe;
	sigemptyset(&sa_pipe.sa_mask);
	sa_pipe.sa_flags = 0;
	sigaction(SIGPIPE, &sa_pipe, nullptr);

	QSocketNotifier *sn_pipe = new QSocketNotifier(sigpipe_fd[0], QSocketNotifier::Read, &app);
	QObject::connect(sn_pipe, &QSocketNotifier::activated, [&]() {
		sn_pipe->setEnabled(false);
		char tmp;
		read(sigpipe_fd[0], &tmp, sizeof(tmp));
		indigo_debug("SIGPIPE caught");
		sn_pipe->setEnabled(true);
	});

	// Handle SIGINT (Ctrl+C) to save config and exit
	if (pipe(sigint_fd)) {
		indigo_error("Couldn't create pipe for SIGINT");
	}
	struct sigaction sa_int;
	sa_int.sa_handler = handle_sigint;
	sigemptyset(&sa_int.sa_mask);
	sa_int.sa_flags = 0;
	sigaction(SIGINT, &sa_int, nullptr);

	QSocketNotifier *sn_int = new QSocketNotifier(sigint_fd[0], QSocketNotifier::Read, &app);
	QObject::connect(sn_int, &QSocketNotifier::activated, [&]() {
		sn_int->setEnabled(false);
		char tmp;
		read(sigint_fd[0], &tmp, sizeof(tmp));
		write_conf();
		indigo_debug("Configuration saved. Exiting...");
		QCoreApplication::quit();
		sn_int->setEnabled(true);
	});
#else
	if (!SetConsoleCtrlHandler(console_handler, TRUE)) {
		indigo_debug("Could not set control handler");
	}
#endif

	return app.exec();
}
