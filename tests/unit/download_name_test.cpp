// Unit test of the names Ain downloads from the Imager Agent (ain_imager_src/downloadname.h).
//
// The agent lists the files of its folder with their subfolders, "M31/IMG_idx001_<md5>.fits". Ain keeps
// the subfolders under its local folder and refuses a name that could point outside it, and finds the hash
// of a downloaded file in the base name alone.
#include <cstdio>
#include <QString>
#include <downloadname.h>

static int passed = 0;
static int failed = 0;

static void check(bool ok, const QString &description) {
	if (ok) {
		passed++;
	} else {
		failed++;
		printf("  FAIL  %s\n", description.toUtf8().constData());
	}
}

static const QString HASH = "0123456789abcdef0123456789abcdef";

static void accepted(const QString &remote, const QString &subdir, const QString &base) {
	QString s, b;
	bool ok = split_download_name(remote, s, b);
	check(ok && s == subdir && b == base, QString("'%1' is '%2' in '%3', got %4 '%5' '%6'").arg(remote, base, subdir).arg(ok).arg(b, s));
}

static void refused(const QString &remote) {
	QString s, b;
	check(!split_download_name(remote, s, b), QString("'%1' is refused").arg(remote));
}

int main() {
	accepted("NAME_idx001_" + HASH + ".fits", "", "NAME_idx001_" + HASH + ".fits");
	accepted("a/b/NAME_idx001_" + HASH + ".fits", "a/b", "NAME_idx001_" + HASH + ".fits");
	accepted("scheduler/2026-12-09/M 31/x.fits", "scheduler/2026-12-09/M 31", "x.fits");
	accepted("a\\b\\x.fits", "a/b", "x.fits");
	accepted("a/b/c/d/x.fits", "a/b/c/d", "x.fits");
	accepted("v1.2/..x.fits", "v1.2", "..x.fits");

	refused("");
	refused("../x");
	refused("a/../../x");
	refused("/etc/x");
	refused("\\x");
	refused("a\\..\\x");
	refused("C:/x");
	refused("C:x");
	refused("x.fits:stream");
	refused("a//b");
	refused("./x");
	refused("a/.");
	refused("a/");
	refused("a/. ./x");
	refused("a/.. /x");
	refused(QString("a/x\ny.fits"));
	refused(QString("a/x") + QChar(0x7f) + ".fits");
	refused("a/b/c/d/e/x.fits");

	check(download_base_name("M_31/v1.2/NAME_" + HASH + ".fits") == "NAME_" + HASH + ".fits", "the base name");
	check(download_name_hash("M_31/NAME_" + HASH + ".fits") == HASH, "the hash with an '_' in a folder");
	check(download_name_hash("NAME_" + HASH + ".fits") == HASH, "the hash without a folder");
	check(download_name_hash("v1.2/NAME_" + HASH) == HASH, "the hash with a '.' in a folder and no extension");
	check(download_name_hash("M_" + HASH + "/Plain_001.fits") == "001", "the hash is not taken from a folder");

	check(download_format(".fits") == ".fits", "a format is kept");
	check(download_format(".xisf") == ".xisf", "another format is kept");
	check(download_format("/../../x") == ".bin", "a format with a folder is .bin");
	check(download_format(".a\\b") == ".bin", "a format with a backslash is .bin");
	check(download_format("fits") == ".bin", "a format without the dot is .bin");
	check(download_format("") == ".bin", "an empty format is .bin");

	printf("  download_name_test: %d passed, %d failed\n", passed, failed);
	return failed == 0 ? 0 : 1;
}
