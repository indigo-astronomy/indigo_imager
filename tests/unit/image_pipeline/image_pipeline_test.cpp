// Unit test of the image pipeline of common_src.
//
// The images are made in memory: FITS, XISF (plain and compressed), INDIGO RAW, JPEG, PNG and TIFF, and a small
// DNG for LibRaw. The test loads them as Ain does with create_preview() and checks the size, the pixel format and
// the pixel values of the preview, then the debayering, the stretch, the image statistics, the SNR of a star, the
// image inspector and the live stacker on star fields drawn with known positions and sizes.
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cmath>
#include <clocale>
#include <vector>
#include <string>
#include <QApplication>
#include <QBuffer>
#include <QElapsedTimer>
#include <QThread>
#include <QThreadPool>
#include <QImage>
#include <zlib.h>
#include <lz4.h>
#include <lz4hc.h>
#include <imagepreview.h>
#include <stretcher.h>
#include <image_stats.h>
#include <snr_calculator.h>
#include <image_inspector.h>
#include <QGraphicsView>
#include <imageviewer.h>
#include <image_inspector_overlay.h>
#include <live_stacker.h>
#include <fits.h>
#include <xisf.h>
#include <dslr_raw.h>

typedef std::vector<uint8_t> Bytes;

static int passed = 0;
static int failed = 0;

static void check(bool ok, const char *format, ...) {
	if (ok) {
		passed++;
		return;
	}
	failed++;
	va_list args;
	va_start(args, format);
	printf("  FAIL  ");
	vprintf(format, args);
	printf("\n");
	va_end(args);
}

static void section(const char *name) {
	printf("--- %s\n", name);
}

static bool near(double value, double expected, double tolerance) {
	return fabs(value - expected) <= tolerance;
}

static stretch_config_t config(uint8_t level = 0, uint32_t bayer = BAYER_PAT_AUTO, uint8_t balance = 0) {
	stretch_config_t sconfig;
	sconfig.stretch_level = level;
	sconfig.balance = balance;
	sconfig.bayer_pattern = bayer;
	return sconfig;
}

static preview_image *load(const Bytes &file, const char *format = ".fits", stretch_config_t sconfig = config()) {
	return create_preview((unsigned char *)file.data(), file.size(), format, sconfig);
}

// the value of the first channel of the pixel, -1 without a preview
static double value_at(const preview_image *image, int x, int y) {
	double r = -1, g = -1, b = -1;
	if (image) image->pixel_value(x, y, r, g, b);
	return r;
}

static bool rgb_at(const preview_image *image, int x, int y, double r, double g, double b, double tolerance = 0) {
	double pr = -1, pg = -1, pb = -1;
	if (image == nullptr) return false;
	image->pixel_value(x, y, pr, pg, pb);
	return near(pr, r, tolerance) && near(pg, g, tolerance) && near(pb, b, tolerance);
}

static int grey_at(const QImage *image, int x, int y) {
	return image ? qGray(image->pixel(x, y)) : -1;
}

// ---- random numbers, the same in every run

static uint32_t random_state = 1;

static double uniform() {
	random_state = random_state * 1664525u + 1013904223u;
	return (random_state >> 8) / 16777216.0;
}

static double gaussian() {
	double u1 = uniform(), u2 = uniform();
	if (u1 < 1e-12) u1 = 1e-12;
	return sqrt(-2 * log(u1)) * cos(2 * M_PI * u2);
}

// ---- FITS

static std::string card(const std::string &keyword, const std::string &value) {
	char line[81];
	if (value.empty()) {
		snprintf(line, sizeof(line), "%-80s", keyword.c_str());
	} else {
		snprintf(line, sizeof(line), "%-8s= %20s", keyword.c_str(), value.c_str());
	}
	std::string result(line);
	result.resize(80, ' ');
	return result;
}

static std::string quoted(const std::string &value) {
	std::string padded = value;
	if (padded.size() < 8) padded.resize(8, ' ');
	return "'" + padded + "'";
}

// samples are the values written to the file in the native byte order, the planes of a colour image one
// after the other; the file has them big endian
static Bytes fits_file(int bitpix, int width, int height, int planes, const void *samples, const std::vector<std::string> &cards = {}) {
	std::string header = card("SIMPLE", "T");
	header += card("BITPIX", std::to_string(bitpix));
	header += card("NAXIS", planes > 1 ? "3" : "2");
	header += card("NAXIS1", std::to_string(width));
	header += card("NAXIS2", std::to_string(height));
	if (planes > 1) header += card("NAXIS3", std::to_string(planes));
	for (const std::string &line : cards) header += line;
	header += card("END", "");
	header.resize((header.size() + 2879) / 2880 * 2880, ' ');

	Bytes file(header.begin(), header.end());
	const int sample_size = abs(bitpix) / 8;
	const size_t count = (size_t)width * height * planes;
	const uint8_t *data = (const uint8_t *)samples;
	for (size_t i = 0; i < count; i++) {
		for (int j = sample_size - 1; j >= 0; j--) file.push_back(data[i * sample_size + j]);
	}
	file.resize((file.size() + 2879) / 2880 * 2880, 0);
	return file;
}

// ---- XISF

static const int XISF_DATA_OFFSET = 4096;

// the XML is padded with zeros up to the data, as the INDIGO drivers write it
static Bytes xisf_file(const std::string &image_attributes, const std::string &children, const Bytes &data, const char *location = nullptr) {
	char where[64];
	if (location == nullptr) {
		snprintf(where, sizeof(where), "attachment:%d:%zu", XISF_DATA_OFFSET, data.size());
		location = where;
	}
	std::string xml = "<?xml version='1.0' encoding='UTF-8'?><xisf xmlns='http://www.pixinsight.com/xisf' version='1.0'>";
	xml += "<Image " + image_attributes + " location='" + location + "'>" + children + "</Image></xisf>";

	Bytes file(XISF_DATA_OFFSET, 0);
	memcpy(file.data(), "XISF0100", 8);
	uint32_t xml_length = XISF_DATA_OFFSET - 16;
	memcpy(file.data() + 8, &xml_length, 4);
	memcpy(file.data() + 16, xml.data(), xml.size());
	file.insert(file.end(), data.begin(), data.end());
	return file;
}

template <typename T> static Bytes bytes_of(const std::vector<T> &values) {
	const uint8_t *start = (const uint8_t *)values.data();
	return Bytes(start, start + values.size() * sizeof(T));
}

static Bytes shuffled(const Bytes &data, int item_size) {
	Bytes result(data.size());
	size_t items = data.size() / item_size;
	size_t k = 0;
	for (int j = 0; j < item_size; j++) {
		for (size_t i = 0; i < items; i++) result[k++] = data[i * item_size + j];
	}
	return result;
}

static Bytes zlib_compressed(const Bytes &data) {
	uLongf size = compressBound(data.size());
	Bytes result(size);
	compress(result.data(), &size, data.data(), data.size());
	result.resize(size);
	return result;
}

static Bytes lz4_compressed(const Bytes &data, bool hc) {
	Bytes result(LZ4_compressBound(data.size()));
	int size = hc ?
		LZ4_compress_HC((const char *)data.data(), (char *)result.data(), data.size(), result.size(), 9) :
		LZ4_compress_default((const char *)data.data(), (char *)result.data(), data.size(), result.size());
	result.resize(size);
	return result;
}

// ---- INDIGO RAW

static Bytes raw_file(uint32_t signature, int width, int height, const Bytes &data, const std::string &extension = "") {
	indigo_raw_header header = { signature, (uint32_t)width, (uint32_t)height };
	Bytes file((uint8_t *)&header, (uint8_t *)&header + sizeof(header));
	file.insert(file.end(), data.begin(), data.end());
	file.insert(file.end(), extension.begin(), extension.end());
	return file;
}

// ---- a minimal DNG: an uncompressed 16-bit CFA strip

struct TiffTag {
	uint16_t tag;
	uint16_t type;
	uint32_t count;
	Bytes value;
};

template <typename T> static Bytes le(std::initializer_list<T> values) {
	Bytes result;
	for (T value : values) {
		for (size_t i = 0; i < sizeof(T); i++) result.push_back((uint8_t)((uint64_t)value >> (8 * i)));
	}
	return result;
}

static TiffTag tag_short(uint16_t tag, std::initializer_list<uint16_t> values) {
	return { tag, 3, (uint32_t)values.size(), le<uint16_t>(values) };
}

static TiffTag tag_long(uint16_t tag, uint32_t value) {
	return { tag, 4, 1, le<uint32_t>({ value }) };
}

static TiffTag tag_bytes(uint16_t tag, std::initializer_list<uint8_t> values) {
	return { tag, 1, (uint32_t)values.size(), Bytes(values) };
}

static TiffTag tag_ascii(uint16_t tag, const char *text) {
	Bytes value(text, text + strlen(text) + 1);
	return { tag, 2, (uint32_t)value.size(), value };
}

static TiffTag tag_rationals(uint16_t tag, uint16_t type, std::initializer_list<int32_t> values) {
	return { tag, type, (uint32_t)values.size() / 2, le<int32_t>(values) };
}

// the mosaic is RGGB, every red pixel has red, every green one green and every blue one blue
static Bytes dng_file(int width, int height, uint16_t red, uint16_t green, uint16_t blue) {
	std::vector<uint16_t> mosaic(width * height);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			mosaic[y * width + x] = (y % 2 == 0) ? (x % 2 == 0 ? red : green) : (x % 2 == 0 ? green : blue);
		}
	}
	std::vector<TiffTag> tags = {
		tag_long(254, 0),
		tag_long(256, width),
		tag_long(257, height),
		tag_short(258, { 16 }),
		tag_short(259, { 1 }),
		tag_short(262, { 32803 }),
		tag_ascii(271, "Test"),
		tag_ascii(272, "Sensor"),
		tag_long(273, 0),
		tag_short(274, { 1 }),
		tag_short(277, { 1 }),
		tag_long(278, height),
		tag_long(279, width * height * 2),
		tag_short(284, { 1 }),
		tag_short(33421, { 2, 2 }),
		tag_bytes(33422, { 0, 1, 1, 2 }),
		tag_bytes(50706, { 1, 4, 0, 0 }),
		tag_ascii(50708, "Test Sensor"),
		tag_short(50717, { 65535 }),
		tag_rationals(50721, 10, { 1, 1, 0, 1, 0, 1, 0, 1, 1, 1, 0, 1, 0, 1, 0, 1, 1, 1 }),
		tag_rationals(50728, 5, { 1, 1, 1, 1, 1, 1 }),
		tag_short(50778, { 21 }),
	};
	const uint32_t ifd_size = 2 + 12 * tags.size() + 4;
	uint32_t extra = 8 + ifd_size;
	uint32_t data_offset = extra;
	for (const TiffTag &tag : tags) {
		if (tag.value.size() > 4) data_offset += (tag.value.size() + 1) & ~1u;
	}
	for (TiffTag &tag : tags) {
		if (tag.tag == 273) tag.value = le<uint32_t>({ data_offset });
	}

	Bytes file = { 'I', 'I', 42, 0, 8, 0, 0, 0 };
	Bytes ifd = le<uint16_t>({ (uint16_t)tags.size() });
	Bytes values;
	for (const TiffTag &tag : tags) {
		Bytes entry = le<uint16_t>({ tag.tag, tag.type });
		Bytes count = le<uint32_t>({ tag.count });
		entry.insert(entry.end(), count.begin(), count.end());
		if (tag.value.size() > 4) {
			Bytes offset = le<uint32_t>({ extra + (uint32_t)values.size() });
			entry.insert(entry.end(), offset.begin(), offset.end());
			values.insert(values.end(), tag.value.begin(), tag.value.end());
			if (values.size() % 2) values.push_back(0);
		} else {
			Bytes value = tag.value;
			value.resize(4, 0);
			entry.insert(entry.end(), value.begin(), value.end());
		}
		ifd.insert(ifd.end(), entry.begin(), entry.end());
	}
	Bytes next = le<uint32_t>({ 0 });
	ifd.insert(ifd.end(), next.begin(), next.end());
	file.insert(file.end(), ifd.begin(), ifd.end());
	file.insert(file.end(), values.begin(), values.end());
	Bytes data = bytes_of(mosaic);
	file.insert(file.end(), data.begin(), data.end());
	return file;
}

// ---- Qt formats

static Bytes qt_file(const QImage &image, const char *format, int quality = -1) {
	QByteArray array;
	QBuffer buffer(&array);
	buffer.open(QIODevice::WriteOnly);
	image.save(&buffer, format, quality);
	return Bytes(array.begin(), array.end());
}

// ---- star fields

struct Star {
	double x, y, flux;
};

static std::vector<Star> star_list(int count, int width, int height, int margin) {
	std::vector<Star> stars;
	while ((int)stars.size() < count) {
		Star star = { margin + uniform() * (width - 2 * margin), margin + uniform() * (height - 2 * margin), 15000 + uniform() * 30000 };
		bool apart = true;
		for (const Star &other : stars) {
			if (hypot(star.x - other.x, star.y - other.y) < 20) apart = false;
		}
		if (apart) stars.push_back(star);
	}
	return stars;
}

struct Field {
	int width = 400;
	int height = 300;
	double background = 1000;
	double noise = 10;
	double sigma_x = 1.8;
	double sigma_y = 1.8;
	double angle = 0;          // of the major axis, degrees
	double dx = 0, dy = 0;     // shift of the stars
	double rotation = 0;       // degrees, about the centre
	double saturation = 65535;
	double (*sigma_at)(double x, double y) = nullptr;
};

// a 16-bit frame of the stars, each a gaussian of its flux at its peak
static std::vector<uint16_t> draw(const Field &field, const std::vector<Star> &stars) {
	std::vector<double> frame(field.width * field.height);
	for (double &value : frame) value = field.background + field.noise * gaussian();
	const double cx = (field.width - 1) / 2.0, cy = (field.height - 1) / 2.0;
	const double r = field.rotation * M_PI / 180, a = field.angle * M_PI / 180;
	for (const Star &star : stars) {
		const double x0 = cos(r) * (star.x - cx) - sin(r) * (star.y - cy) + cx + field.dx;
		const double y0 = sin(r) * (star.x - cx) + cos(r) * (star.y - cy) + cy + field.dy;
		double sx = field.sigma_x, sy = field.sigma_y;
		if (field.sigma_at) sx = sy = field.sigma_at(x0, y0);
		for (int y = (int)y0 - 15; y <= (int)y0 + 15; y++) {
			for (int x = (int)x0 - 15; x <= (int)x0 + 15; x++) {
				if (x < 0 || y < 0 || x >= field.width || y >= field.height) continue;
				const double u = cos(a) * (x - x0) + sin(a) * (y - y0);
				const double v = -sin(a) * (x - x0) + cos(a) * (y - y0);
				frame[y * field.width + x] += star.flux * exp(-(u * u / (2 * sx * sx) + v * v / (2 * sy * sy)));
			}
		}
	}
	std::vector<uint16_t> result(frame.size());
	for (size_t i = 0; i < frame.size(); i++) result[i] = (uint16_t)std::max(0.0, std::min(field.saturation, frame[i]));
	return result;
}

static preview_image *preview_of(const Field &field, const std::vector<uint16_t> &frame) {
	return create_preview(field.width, field.height, PIX_FMT_Y16, (char *)frame.data(), config());
}

// ---- FITS

static void test_fits() {
	section("FITS");
	const int w = 32, h = 24;

	std::vector<uint8_t> y8(w * h);
	for (int i = 0; i < w * h; i++) y8[i] = i % 256;
	preview_image *image = load(fits_file(8, w, h, 1, y8.data()));
	check(image && image->width() == w && image->height() == h, "8-bit FITS is %dx%d", w, h);
	check(image && image->m_pix_format == PIX_FMT_Y8, "8-bit FITS is Y8");
	check(value_at(image, 5, 0) == 5 && value_at(image, 3, 2) == 67 && value_at(image, 31, 23) == (w * h - 1) % 256, "8-bit FITS keeps the values");
	check(grey_at(image, 0, 0) == 0 && grey_at(image, 31, 7) == 255, "8-bit FITS is black at 0 and white at 255, got %d %d", grey_at(image, 0, 0), grey_at(image, 31, 7));
	check(grey_at(image, 10, 0) < grey_at(image, 20, 0) && grey_at(image, 20, 0) < grey_at(image, 30, 0), "8-bit FITS is brighter where the values are larger");
	double r, g, b;
	check(image && image->pixel_value(-1, 0, r, g, b) == 0 && image->pixel_value(w, 0, r, g, b) == 0, "a pixel outside the image has no value");
	delete image;

	// unsigned 16-bit as the INDIGO drivers write it, BZERO 32768
	std::vector<uint16_t> values = { 0, 1, 1000, 32767, 32768, 40000, 65534, 65535 };
	std::vector<int16_t> y16(w * h);
	for (int i = 0; i < w * h; i++) y16[i] = (int16_t)((int)values[i % values.size()] - 32768);
	image = load(fits_file(16, w, h, 1, y16.data(), { card("BZERO", "32768"), card("BSCALE", "1") }));
	check(image && image->m_pix_format == PIX_FMT_Y16, "16-bit FITS is Y16");
	bool same = image != nullptr;
	for (int i = 0; i < (int)values.size(); i++) same = same && value_at(image, i, 0) == values[i];
	check(same, "16-bit FITS with BZERO 32768 has 0 to 65535, got %g %g %g", value_at(image, 0, 0), value_at(image, 5, 0), value_at(image, 7, 0));
	delete image;

	// unsigned 32-bit, BZERO 2147483648
	std::vector<uint32_t> values32 = { 0, 1, 70000, 2147483647u, 2147483648u, 3000000000u, 4294967295u };
	std::vector<int32_t> y32(w * h);
	for (int i = 0; i < w * h; i++) y32[i] = (int32_t)((int64_t)values32[i % values32.size()] - 2147483648LL);
	image = load(fits_file(32, w, h, 1, y32.data(), { card("BZERO", "2147483648") }));
	check(image && image->m_pix_format == PIX_FMT_Y32, "32-bit FITS is Y32");
	same = image != nullptr;
	for (int i = 0; i < (int)values32.size(); i++) same = same && (uint32_t)value_at(image, i, 0) == values32[i];
	check(same, "32-bit FITS with BZERO 2147483648 keeps the values, got %.0f %.0f %.0f %.0f", value_at(image, 2, 0), value_at(image, 4, 0), value_at(image, 5, 0), value_at(image, 6, 0));
	delete image;

	std::vector<float> f32(w * h);
	for (int i = 0; i < w * h; i++) f32[i] = i * 0.25f;
	image = load(fits_file(-32, w, h, 1, f32.data()));
	check(image && image->m_pix_format == PIX_FMT_F32, "float FITS is F32");
	check(value_at(image, 1, 0) == 0.25 && value_at(image, 0, 10) == 80, "float FITS keeps the values");
	delete image;

	// BSCALE and BZERO of a float image
	image = load(fits_file(-32, w, h, 1, f32.data(), { card("BZERO", "10"), card("BSCALE", "2") }));
	check(near(value_at(image, 1, 0), (0.25 + 10) * 2, 1e-4), "float FITS with BZERO 10 and BSCALE 2 is (value + 10) * 2, got %g", value_at(image, 1, 0));
	delete image;

	// colour: three planes
	std::vector<uint8_t> rgb8(w * h * 3);
	for (int i = 0; i < w * h; i++) {
		rgb8[i] = 10;
		rgb8[w * h + i] = 20 + i % 7;
		rgb8[2 * w * h + i] = 30;
	}
	image = load(fits_file(8, w, h, 3, rgb8.data(), { card("CTYPE3", quoted("RGB")) }));
	check(image && image->m_pix_format == PIX_FMT_RGB24, "8-bit colour FITS is RGB24");
	check(rgb_at(image, 3, 0, 10, 23, 30), "8-bit colour FITS takes the planes as red, green and blue");
	delete image;

	std::vector<int16_t> rgb16(w * h * 3);
	for (int i = 0; i < w * h; i++) {
		rgb16[i] = 1000 - 32768;
		rgb16[w * h + i] = 2000 - 32768;
		rgb16[2 * w * h + i] = 60000 - 32768;
	}
	image = load(fits_file(16, w, h, 3, rgb16.data(), { card("BZERO", "32768") }));
	check(image && image->m_pix_format == PIX_FMT_RGB48, "16-bit colour FITS is RGB48");
	check(rgb_at(image, 7, 9, 1000, 2000, 60000), "16-bit colour FITS keeps the values");
	delete image;

	std::vector<int32_t> rgb32(w * h * 3, 5);
	image = load(fits_file(32, w, h, 3, rgb32.data()));
	check(image && image->m_pix_format == PIX_FMT_RGB96, "32-bit colour FITS is RGB96");
	delete image;

	std::vector<float> rgbf(w * h * 3);
	for (int i = 0; i < w * h * 3; i++) rgbf[i] = i / (w * h) + 0.5f;
	image = load(fits_file(-32, w, h, 3, rgbf.data()));
	check(image && image->m_pix_format == PIX_FMT_RGBF, "float colour FITS is RGBF");
	check(rgb_at(image, 1, 1, 0.5, 1.5, 2.5), "float colour FITS keeps the values");
	delete image;

	// a header longer than one block
	std::vector<std::string> comments;
	for (int i = 0; i < 40; i++) comments.push_back(card("COMMENT", ""));
	image = load(fits_file(8, w, h, 1, y8.data(), comments));
	check(image && value_at(image, 3, 2) == 67, "FITS with a header of two blocks reads the data after the header");
	delete image;

	section("FITS that cannot be shown");
	Bytes file = fits_file(8, w, h, 1, y8.data());
	file.resize(2880 + 100);
	check(load(file) == nullptr, "FITS with less data than NAXIS1 * NAXIS2 is refused");
	std::vector<uint8_t> line(w);
	check(load(fits_file(8, w, 1, 1, line.data(), {})) != nullptr, "a FITS of one row is shown");
	std::string header = card("SIMPLE", "T") + card("BITPIX", "12") + card("NAXIS", "2") + card("END", "");
	header.resize(2880, ' ');
	check(load(Bytes(header.begin(), header.end())) == nullptr, "FITS with BITPIX 12 is refused");
	header = card("SIMPLE", "T") + card("NAXIS", "2") + card("END", "");
	header.resize(2880, ' ');
	check(load(Bytes(header.begin(), header.end())) == nullptr, "FITS without BITPIX is refused");
	header = card("SIMPLE", "T") + card("BITPIX", "8") + card("NAXIS", "1") + card("NAXIS1", "100") + card("END", "");
	header.resize(5760, ' ');
	check(load(Bytes(header.begin(), header.end())) == nullptr, "FITS with one axis is refused");
	header = card("SIMPLE", "T") + card("BITPIX", "8") + card("NAXIS", "3") + card("NAXIS1", "4") + card("NAXIS2", "4") + card("NAXIS3", "2") + card("CTYPE3", quoted("RGB")) + card("END", "");
	header.resize(5760, ' ');
	check(load(Bytes(header.begin(), header.end())) == nullptr, "FITS with RGB in CTYPE3 and two planes is refused");
	std::vector<double> f64(w * h, 1.0);
	check(load(fits_file(-64, w, h, 1, f64.data())) == nullptr, "FITS with BITPIX -64 is refused");
	Bytes short_file = { 'S', 'I', 'M', 'P', 'L', 'E' };
	check(load(short_file) == nullptr, "FITS shorter than a block is refused");

	fits_header fh;
	file = fits_file(16, w, h, 1, y16.data(), { card("BAYERPAT", quoted("GRBG")), card("XBAYROFF", "1"), card("YBAYROFF", "0"), card("DATAMIN", "12"), card("BLANK", "-32768") });
	check(fits_read_header(file.data(), file.size(), &fh) == FITS_OK, "fits_read_header reads a header");
	check(!strcmp(fh.bayerpat, "GRBG") && fh.xbayeroff == 1 && fh.ybayeroff == 0, "fits_read_header reads BAYERPAT, XBAYROFF and YBAYROFF");
	check(fh.data_min_found && fh.data_min == 12 && fh.blank_found && fh.blank == -32768, "fits_read_header reads DATAMIN and BLANK");
	check(fits_get_buffer_size(&fh) == w * h * 2, "fits_get_buffer_size is %d", w * h * 2);
	file = fits_file(-32, w, h, 1, f32.data(), { card("BLANK", "0") });
	check(fits_read_header(file.data(), file.size(), &fh) == FITS_OK && !fh.blank_found, "BLANK of a float FITS is ignored");
}

// ---- XISF

static std::string geometry(int w, int h, int channels) {
	return "geometry='" + std::to_string(w) + ":" + std::to_string(h) + ":" + std::to_string(channels) + "'";
}

static void test_xisf() {
	section("XISF");
	const int w = 40, h = 30;

	std::vector<uint16_t> y16(w * h);
	for (int i = 0; i < w * h; i++) y16[i] = i * 50;
	const std::string mono16 = geometry(w, h, 1) + " imageType='Light' sampleFormat='UInt16' colorSpace='Gray'";
	const std::string properties =
		"<FITSKeyword name='IMAGETYP' value='Light' comment='Frame type'/>"
		"<Property id='Observation:Time:Start' type='TimePoint' value='2026-12-11T20:00:00Z'/>"
		"<Property id='Instrument:Camera:Name' type='String'>CCD Imager Simulator</Property>"
		"<Property id='Instrument:ExposureTime' type='Float32' value='30'/>"
		"<Property id='Instrument:Sensor:Temperature' type='Float32' value='-10.5'/>";
	Bytes file = xisf_file(mono16, properties, bytes_of(y16));
	preview_image *image = load(file, ".xisf");
	check(image && image->width() == w && image->height() == h && image->m_pix_format == PIX_FMT_Y16, "16-bit XISF is Y16 of %dx%d", w, h);
	check(value_at(image, 3, 0) == 150 && value_at(image, 0, 2) == 4000, "16-bit XISF keeps the values");
	delete image;

	xisf_metadata metadata;
	check(xisf_read_metadata(file.data(), file.size(), &metadata) == XISF_OK, "xisf_read_metadata reads the header");
	check(metadata.bitpix == 16 && metadata.channels == 1 && metadata.data_offset == XISF_DATA_OFFSET && metadata.data_size == w * h * 2, "the metadata has the format and the location of the data");
	check(!strcmp(metadata.camera_name, "CCD Imager Simulator") && metadata.exposure_time == 30 && metadata.sensor_temperature == -10.5f, "the metadata has the camera, the exposure and the temperature");
	check(!strcmp(metadata.observation_time, "2026-12-11T20:00:00Z") && !strcmp(metadata.image_type, "Light"), "the metadata has the time and the frame type");

	std::vector<uint8_t> y8(w * h, 77);
	image = load(xisf_file(geometry(w, h, 1) + " sampleFormat='UInt8' colorSpace='Gray'", "", bytes_of(y8)), ".xisf");
	check(image && image->m_pix_format == PIX_FMT_Y8 && value_at(image, 5, 5) == 77, "8-bit XISF is Y8");
	delete image;

	std::vector<uint32_t> y32(w * h, 123456);
	image = load(xisf_file(geometry(w, h, 1) + " sampleFormat='UInt32' colorSpace='Gray'", "", bytes_of(y32)), ".xisf");
	check(image && image->m_pix_format == PIX_FMT_Y32 && value_at(image, 5, 5) == 123456, "32-bit XISF is Y32");
	delete image;

	std::vector<float> f32(w * h, 0.75f);
	image = load(xisf_file(geometry(w, h, 1) + " sampleFormat='Float32' colorSpace='Gray'", "", bytes_of(f32)), ".xisf");
	check(image && image->m_pix_format == PIX_FMT_F32 && value_at(image, 5, 5) == 0.75, "float XISF is F32");
	delete image;

	// colour, normal storage: RGBRGB...
	std::vector<uint8_t> normal8(w * h * 3);
	for (int i = 0; i < w * h; i++) {
		normal8[3 * i] = 1;
		normal8[3 * i + 1] = 2;
		normal8[3 * i + 2] = 3;
	}
	image = load(xisf_file(geometry(w, h, 3) + " pixelStorage='Normal' sampleFormat='UInt8' colorSpace='RGB'", "", bytes_of(normal8)), ".xisf");
	check(image && image->m_pix_format == PIX_FMT_RGB24 && rgb_at(image, 4, 4, 1, 2, 3), "8-bit colour XISF in normal storage is RGB24");
	delete image;

	std::vector<uint16_t> normal16(w * h * 3);
	for (int i = 0; i < w * h; i++) {
		normal16[3 * i] = 100;
		normal16[3 * i + 1] = 200;
		normal16[3 * i + 2] = 300;
	}
	image = load(xisf_file(geometry(w, h, 3) + " pixelStorage='Normal' sampleFormat='UInt16' colorSpace='RGB'", "", bytes_of(normal16)), ".xisf");
	check(image && image->m_pix_format == PIX_FMT_RGB48 && rgb_at(image, 4, 4, 100, 200, 300), "16-bit colour XISF in normal storage is RGB48");
	delete image;

	// planar storage, the default
	std::vector<uint16_t> planar16(w * h * 3);
	for (int i = 0; i < w * h; i++) {
		planar16[i] = 100;
		planar16[w * h + i] = 200;
		planar16[2 * w * h + i] = 300;
	}
	image = load(xisf_file(geometry(w, h, 3) + " sampleFormat='UInt16' colorSpace='RGB'", "", bytes_of(planar16)), ".xisf");
	check(image && image->m_pix_format == PIX_FMT_RGB48 && rgb_at(image, 4, 4, 100, 200, 300), "16-bit colour XISF in planar storage is RGB48");
	delete image;

	std::vector<float> planarf(w * h * 3, 0.5f);
	image = load(xisf_file(geometry(w, h, 3) + " pixelStorage='Planar' sampleFormat='Float32' colorSpace='RGB'", "", bytes_of(planarf)), ".xisf");
	check(image && image->m_pix_format == PIX_FMT_RGBF, "float colour XISF in planar storage is RGBF");
	delete image;

	std::vector<uint32_t> normal32(w * h * 3, 7);
	image = load(xisf_file(geometry(w, h, 3) + " pixelStorage='Normal' sampleFormat='UInt32' colorSpace='RGB'", "", bytes_of(normal32)), ".xisf");
	check(image && image->m_pix_format == PIX_FMT_RGB96, "32-bit colour XISF in normal storage is RGB96");
	delete image;

	section("XISF compressed");
	const Bytes plain = bytes_of(y16);
	struct {
		const char *name;
		Bytes data;
	} compressions[] = {
		{ "zlib", zlib_compressed(plain) },
		{ "zlib+sh", zlib_compressed(shuffled(plain, 2)) },
		{ "lz4", lz4_compressed(plain, false) },
		{ "lz4+sh", lz4_compressed(shuffled(plain, 2), false) },
		{ "lz4hc", lz4_compressed(plain, true) },
		{ "lz4hc+sh", lz4_compressed(shuffled(plain, 2), true) },
	};
	for (auto &compression : compressions) {
		std::string attributes = mono16 + " compression='" + compression.name + ":" + std::to_string(plain.size()) + (strchr(compression.name, '+') ? ":2'" : "'");
		image = load(xisf_file(attributes, "", compression.data), ".xisf");
		check(image && value_at(image, 3, 0) == 150 && value_at(image, 39, 29) == (w * h - 1) * 50, "XISF compressed with %s keeps the values", compression.name);
		delete image;

		Bytes broken = compression.data;
		for (size_t i = 0; i < broken.size(); i += 3) broken[i] ^= 0x5a;
		check(load(xisf_file(attributes, "", broken), ".xisf") == nullptr, "XISF with broken %s data is refused", compression.name);
	}
	image = load(xisf_file(mono16 + " compression='zstd:" + std::to_string(plain.size()) + "'", "", plain), ".xisf");
	check(image == nullptr, "XISF compressed with zstd is refused");

	section("XISF with too long or missing texts");
	for (int length : { 29, 30, 31, 300 }) {
		const std::string name(length, 'z');
		check(load(xisf_file(mono16 + " compression='" + name + ":" + std::to_string(plain.size()) + "'", "", plain), ".xisf") == nullptr, "XISF with a compression name of %d characters is refused", length);
	}
	const std::string long_text(400, 'x');
	file = xisf_file(geometry(w, h, 1) + " sampleFormat='UInt16' imageType='" + long_text + "' colorSpace='" + long_text + "'",
		"<ColorFilterArray pattern='" + long_text + "' width='2' height='2'/>"
		"<Property id='Instrument:Camera:Name' type='String'>" + long_text + "</Property>"
		"<Property id='Observation:Time:Start' type='TimePoint' value='" + long_text + "'/>"
		"<Property id='" + long_text + "' type='String' value='1'/>", plain);
	check(xisf_read_metadata(file.data(), file.size(), &metadata) == XISF_OK, "XISF with too long texts is read");
	check(strnlen(metadata.image_type, sizeof(metadata.image_type)) == sizeof(metadata.image_type) - 1 &&
		strnlen(metadata.color_space, sizeof(metadata.color_space)) == sizeof(metadata.color_space) - 1 &&
		strnlen(metadata.bayer_pattern, sizeof(metadata.bayer_pattern)) == sizeof(metadata.bayer_pattern) - 1 &&
		strnlen(metadata.camera_name, sizeof(metadata.camera_name)) == sizeof(metadata.camera_name) - 1 &&
		strnlen(metadata.observation_time, sizeof(metadata.observation_time)) == sizeof(metadata.observation_time) - 1, "the too long texts are cut and terminated");
	file = xisf_file(mono16, "<FITSKeyword name='BAYERPAT' value='' comment=''/><FITSKeyword comment='x'/><Property type='String'>x</Property>", plain);
	check(xisf_read_metadata(file.data(), file.size(), &metadata) == XISF_OK && metadata.bayer_pattern[0] == '\0', "an empty BAYERPAT and elements without a name are ignored");
	file = xisf_file(mono16, "<FITSKeyword name='BAYERPAT' value=\"'RGGB    '\" comment=''/>", plain);
	check(xisf_read_metadata(file.data(), file.size(), &metadata) == XISF_OK && !strcmp(metadata.bayer_pattern, "RGGB"), "the BAYERPAT keyword is read without quotes and spaces");

	section("damaged XISF");
	// the file is copied to a buffer of its own size, the memory checkers see every read after its end
	file = xisf_file(mono16, properties, plain);
	for (size_t size : { (size_t)4, (size_t)12, (size_t)16, (size_t)20, (size_t)200, (size_t)XISF_DATA_OFFSET - 1, (size_t)XISF_DATA_OFFSET, file.size() / 2 + 100, file.size() - 1 }) {
		check(load(Bytes(file.begin(), file.begin() + size), ".xisf") == nullptr, "XISF cut to %zu bytes is refused", size);
	}
	check(load(xisf_file(geometry(w, h + 1, 1) + " sampleFormat='UInt16' colorSpace='Gray'", "", plain), ".xisf") == nullptr, "XISF with less data than its geometry needs is refused");
	check(load(xisf_file(geometry(60000, 60000, 3) + " sampleFormat='UInt16' colorSpace='RGB'", "", plain), ".xisf") == nullptr, "XISF with a too large geometry is refused");
	check(load(xisf_file(geometry(-w, -h, 1) + " sampleFormat='UInt16' colorSpace='Gray'", "", plain), ".xisf") == nullptr, "XISF with a negative geometry is refused");
	for (const char *location : { "attachment:-100:2400", "attachment:4096:-1", "attachment:2147483647:2147483647" }) {
		check(load(xisf_file(mono16, "", plain, location), ".xisf") == nullptr, "XISF with its data at %s is refused", location);
	}
	for (auto &compression : compressions) {
		const bool shuffle = strchr(compression.name, '+') != nullptr;
		auto described = [&](const std::string &size, const char *item) { return mono16 + " compression='" + compression.name + ":" + size + (shuffle ? item : "") + "'"; };
		const std::string right = std::to_string(plain.size());
		Bytes cut = xisf_file(described(right, ":2"), "", compression.data);
		cut.resize(cut.size() - 20);
		check(load(cut, ".xisf") == nullptr, "cut XISF compressed with %s is refused", compression.name);
		check(load(xisf_file(described(std::to_string(plain.size() / 2), ":2"), "", compression.data), ".xisf") == nullptr, "XISF with a too small size of its %s data is refused", compression.name);
		check(load(xisf_file(described(std::to_string(plain.size() * 2), ":2"), "", compression.data), ".xisf") == nullptr, "XISF with a too large size of its %s data is refused", compression.name);
		check(load(xisf_file(described("-1", ":2"), "", compression.data), ".xisf") == nullptr, "XISF with a negative size of its %s data is refused", compression.name);
		if (shuffle) check(load(xisf_file(described(right, ":-2"), "", compression.data), ".xisf") == nullptr, "XISF with a negative item size of its %s data is refused", compression.name);
	}

	section("XISF that cannot be shown");
	check(load(xisf_file(geometry(w, h, 2) + " sampleFormat='UInt16'", "", plain), ".xisf") == nullptr, "XISF with two channels is refused");
	check(load(xisf_file(geometry(w, h, 1) + " sampleFormat='Float64'", "", plain), ".xisf") == nullptr, "XISF with Float64 samples is refused");
	check(load(xisf_file("geometry='10:10' sampleFormat='UInt16'", "", plain), ".xisf") == nullptr, "XISF with a geometry without channels is refused");
	check(load(xisf_file(mono16, "", plain, "url(http://example.com/x)"), ".xisf") == nullptr, "XISF with its data in a URL is refused");
	check(load(xisf_file(mono16, "", plain, "attachment:4096"), ".xisf") == nullptr, "XISF with a location without the size is refused");
	file = xisf_file(mono16, "", plain);
	file.resize(file.size() - 10);
	check(load(file, ".xisf") == nullptr, "XISF with less data than the location gives is refused");
	file = xisf_file(mono16, "", plain);
	std::string no_image = "<xisf version='1.0'><Metadata/></xisf>";
	memset(file.data() + 16, 0, XISF_DATA_OFFSET - 16);
	memcpy(file.data() + 16, no_image.data(), no_image.size());
	check(load(file, ".xisf") == nullptr, "XISF without an image is refused");
	memset(file.data() + 16, ' ', XISF_DATA_OFFSET - 16);
	check(xisf_read_metadata(file.data(), file.size(), &metadata) == XISF_NOT_XISF, "XISF without XML is not XISF");
	file[0] = 'Y';
	check(xisf_read_metadata(file.data(), file.size(), &metadata) == XISF_NOT_XISF, "XISF with another signature is not XISF");
	check(xisf_read_metadata(nullptr, 0, &metadata) == XISF_INVALIDPARAM, "xisf_read_metadata without data is an invalid parameter");
}

// ---- INDIGO RAW

static void test_raw() {
	section("INDIGO RAW");
	const int w = 20, h = 10;

	std::vector<uint8_t> y8(w * h);
	for (int i = 0; i < w * h; i++) y8[i] = i;
	preview_image *image = load(raw_file(INDIGO_RAW_MONO8, w, h, bytes_of(y8)), ".raw");
	check(image && image->width() == w && image->m_pix_format == PIX_FMT_Y8 && value_at(image, 3, 1) == 23, "8-bit RAW is Y8 and keeps the values");
	delete image;

	std::vector<uint16_t> y16(w * h);
	for (int i = 0; i < w * h; i++) y16[i] = i * 300;
	image = load(raw_file(INDIGO_RAW_MONO16, w, h, bytes_of(y16)), ".raw");
	check(image && image->m_pix_format == PIX_FMT_Y16 && value_at(image, 3, 1) == 6900, "16-bit RAW is Y16 and keeps the values");
	delete image;

	std::vector<uint8_t> rgb24(w * h * 3, 9);
	image = load(raw_file(INDIGO_RAW_RGB24, w, h, bytes_of(rgb24)), ".raw");
	check(image && image->m_pix_format == PIX_FMT_RGB24 && rgb_at(image, 2, 2, 9, 9, 9), "colour 8-bit RAW is RGB24");
	delete image;

	std::vector<uint16_t> rgb48(w * h * 3, 900);
	image = load(raw_file(INDIGO_RAW_RGB48, w, h, bytes_of(rgb48)), ".raw");
	check(image && image->m_pix_format == PIX_FMT_RGB48 && rgb_at(image, 2, 2, 900, 900, 900), "colour 16-bit RAW is RGB48");
	delete image;

	// a mosaic with the pattern in the keywords after the data
	std::vector<uint16_t> mosaic(w * h);
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) mosaic[y * w + x] = (y % 2 == 0) ? (x % 2 == 0 ? 2000 : 1000) : (x % 2 == 0 ? 3000 : 2000);
	}
	const std::string keywords = "SIMPLE=T;BAYERPAT='GRBG';XBAYROFF=0;";
	image = load(raw_file(INDIGO_RAW_MONO16, w, h, bytes_of(mosaic), keywords), ".raw");
	check(image && image->m_pix_format == PIX_FMT_RGB48, "16-bit RAW with BAYERPAT is debayered");
	check(rgb_at(image, 7, 5, 1000, 2000, 3000), "16-bit RAW with BAYERPAT GRBG has red 1000, green 2000 and blue 3000");
	delete image;

	image = load(raw_file(INDIGO_RAW_MONO16, w, h, bytes_of(mosaic), keywords), ".raw", config(0, BAYER_PAT_NONE));
	check(image && image->m_pix_format == PIX_FMT_Y16, "16-bit RAW with BAYERPAT is not debayered with no debayering");
	delete image;

	image = load(raw_file(INDIGO_RAW_MONO16, w, h, bytes_of(mosaic)), ".raw", config(0, BAYER_PAT_GBRG));
	check(image && image->m_pix_format == PIX_FMT_RGB48 && rgb_at(image, 7, 5, 3000, 2000, 1000), "16-bit RAW without BAYERPAT is debayered as GBRG when GBRG is chosen");
	delete image;

	image = load(raw_file(INDIGO_RAW_MONO8, w, h, bytes_of(y8), "SIMPLE=T;BAYERPAT='RGGB';"), ".raw");
	check(image && image->m_pix_format == PIX_FMT_RGB24, "8-bit RAW with BAYERPAT is debayered");
	delete image;

	section("INDIGO RAW that cannot be shown");
	Bytes file = raw_file(INDIGO_RAW_MONO8, w, h, {});
	file.resize(6);
	check(create_raw_preview(file.data(), file.size(), config()) == nullptr, "RAW shorter than its header is refused");
	check(load(raw_file(0x34574152, w, h, bytes_of(y8)), ".raw") == nullptr, "RAW of an unknown kind is refused");
}

// ---- debayering

static std::vector<uint8_t> mosaic8(int w, int h, const char *pattern, int red, int green, int blue) {
	std::vector<uint8_t> result(w * h);
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			char c = pattern[(y % 2) * 2 + x % 2];
			result[y * w + x] = c == 'R' ? red : c == 'G' ? green : blue;
		}
	}
	return result;
}

template <typename T> static std::vector<T> widened(const std::vector<uint8_t> &values, double scale) {
	std::vector<T> result(values.size());
	for (size_t i = 0; i < values.size(); i++) result[i] = (T)(values[i] * scale);
	return result;
}

static void test_debayer() {
	section("debayering");
	int w = 16, h = 12;
	struct {
		const char *name;
		uint32_t format8, format16, format32, formatf;
	} patterns[] = {
		{ "RGGB", PIX_FMT_SRGGB8, PIX_FMT_SRGGB16, PIX_FMT_SRGGB32, PIX_FMT_SRGGBF },
		{ "GRBG", PIX_FMT_SGRBG8, PIX_FMT_SGRBG16, PIX_FMT_SGRBG32, PIX_FMT_SGRBGF },
		{ "GBRG", PIX_FMT_SGBRG8, PIX_FMT_SGBRG16, PIX_FMT_SGBRG32, PIX_FMT_SGBRGF },
		{ "BGGR", PIX_FMT_SBGGR8, PIX_FMT_SBGGR16, PIX_FMT_SBGGR32, PIX_FMT_SBGGRF },
	};
	for (auto &pattern : patterns) {
		// an even and an odd size, each of the four corners is of each colour in one of them
		for (int odd = 0; odd < 2; odd++) {
			const int ow = w - odd, oh = h - odd;
			std::vector<uint8_t> raw = mosaic8(ow, oh, pattern.name, 200, 100, 40);
			preview_image *image = create_preview(ow, oh, pattern.format8, (char *)raw.data(), config());
			check(image && image->m_pix_format == PIX_FMT_RGB24, "8-bit %s is RGB24", pattern.name);
			int wrong = 0, wrong_x = -1, wrong_y = -1;
			for (int y = 0; y < oh; y++) {
				for (int x = 0; x < ow; x++) {
					if (!rgb_at(image, x, y, 200, 100, 40)) {
						wrong++;
						wrong_x = x;
						wrong_y = y;
					}
				}
			}
			check(image && wrong == 0, "8-bit %s of %dx%d has red 200, green 100 and blue 40 everywhere, %d pixels have not, the last at %d, %d", pattern.name, ow, oh, wrong, wrong_x, wrong_y);
			delete image;
		}
		std::vector<uint8_t> raw = mosaic8(w, h, pattern.name, 200, 100, 40);
		preview_image *image;

		std::vector<uint16_t> raw16 = widened<uint16_t>(raw, 256);
		image = create_preview(w, h, pattern.format16, (char *)raw16.data(), config());
		check(image && image->m_pix_format == PIX_FMT_RGB48 && rgb_at(image, 5, 5, 51200, 25600, 10240) && rgb_at(image, 0, 0, 51200, 25600, 10240), "16-bit %s is RGB48 with the colours", pattern.name);
		delete image;

		std::vector<uint32_t> raw32 = widened<uint32_t>(raw, 65536);
		image = create_preview(w, h, pattern.format32, (char *)raw32.data(), config());
		check(image && image->m_pix_format == PIX_FMT_RGB96 && rgb_at(image, 6, 7, 200 * 65536.0, 100 * 65536.0, 40 * 65536.0), "32-bit %s is RGB96 with the colours", pattern.name);
		delete image;

		std::vector<float> rawf = widened<float>(raw, 1 / 256.0);
		image = create_preview(w, h, pattern.formatf, (char *)rawf.data(), config());
		check(image && image->m_pix_format == PIX_FMT_RGBF && rgb_at(image, 15, 11, 200 / 256.0, 100 / 256.0, 40 / 256.0, 1e-6), "float %s is RGBF with the colours", pattern.name);
		delete image;
	}
	w = 16;
	h = 12;

	// large enough to be debayered by several threads
	const int W = 640, H = 480;
	std::vector<uint16_t> big = widened<uint16_t>(mosaic8(W, H, "RGGB", 200, 100, 40), 256);
	preview_image *image = create_preview(W, H, PIX_FMT_SRGGB16, (char *)big.data(), config());
	bool everywhere = image != nullptr;
	for (int y = 0; y < H && everywhere; y += 7) {
		for (int x = 0; x < W; x += 13) everywhere = everywhere && rgb_at(image, x, y, 51200, 25600, 10240);
	}
	check(everywhere && rgb_at(image, W - 1, H - 1, 51200, 25600, 10240), "a 640x480 RGGB image debayered in threads has the colours in every row");
	delete image;

	// from the files
	std::vector<uint8_t> raw = mosaic8(w, h, "BGGR", 200, 100, 40);
	image = load(fits_file(8, w, h, 1, raw.data(), { card("BAYERPAT", quoted("BGGR")) }));
	check(image && image->m_pix_format == PIX_FMT_RGB24 && rgb_at(image, 4, 4, 200, 100, 40), "8-bit FITS with BAYERPAT BGGR is debayered");
	delete image;
	image = load(fits_file(8, w, h, 1, raw.data(), { card("BAYERPAT", quoted("BGGR")) }), ".fits", config(0, BAYER_PAT_NONE));
	check(image && image->m_pix_format == PIX_FMT_Y8, "8-bit FITS with BAYERPAT is not debayered with no debayering");
	delete image;
	image = load(fits_file(8, w, h, 1, raw.data()), ".fits", config(0, BAYER_PAT_BGGR));
	check(image && image->m_pix_format == PIX_FMT_RGB24 && rgb_at(image, 4, 4, 200, 100, 40), "8-bit FITS without BAYERPAT is debayered as BGGR when BGGR is chosen");
	delete image;
	image = load(fits_file(8, w, h, 1, raw.data(), { card("BAYERPAT", quoted("RGGB")) }), ".fits", config(0, BAYER_PAT_BGGR));
	check(image && rgb_at(image, 4, 4, 200, 100, 40), "the chosen pattern wins over BAYERPAT of the FITS");
	delete image;

	std::vector<float> rawf = widened<float>(raw, 1);
	image = load(fits_file(-32, w, h, 1, rawf.data(), { card("BAYERPAT", quoted("BGGR")) }));
	check(image && image->m_pix_format == PIX_FMT_RGBF && rgb_at(image, 4, 4, 200, 100, 40), "float FITS with BAYERPAT is debayered to RGBF");
	delete image;

	std::vector<uint16_t> raw16 = widened<uint16_t>(mosaic8(w, h, "GBRG", 200, 100, 40), 1);
	image = load(xisf_file(geometry(w, h, 1) + " sampleFormat='UInt16' colorSpace='Gray'", "<ColorFilterArray pattern='GBRG' width='2' height='2'/>", bytes_of(raw16)), ".xisf");
	check(image && image->m_pix_format == PIX_FMT_RGB48 && rgb_at(image, 4, 4, 200, 100, 40), "XISF with a ColorFilterArray GBRG is debayered");
	delete image;
	image = load(xisf_file(geometry(w, h, 1) + " sampleFormat='UInt16' colorSpace='Gray'", "<FITSKeyword name='BAYERPAT' value=\"'GBRG    '\" comment=''/>", bytes_of(raw16)), ".xisf");
	check(image && image->m_pix_format == PIX_FMT_RGB48 && rgb_at(image, 4, 4, 200, 100, 40), "XISF with the FITS keyword BAYERPAT GBRG is debayered");
	delete image;
	image = load(xisf_file(geometry(w, h, 1) + " sampleFormat='UInt16' colorSpace='Gray'", "<Property id='PCL:CFASourcePattern' type='String'>GBRG</Property>", bytes_of(raw16)), ".xisf");
	check(image && image->m_pix_format == PIX_FMT_RGB48 && rgb_at(image, 4, 4, 200, 100, 40), "XISF with the PixInsight property CFASourcePattern GBRG is debayered");
	delete image;
	const Bytes compressed = zlib_compressed(bytes_of(raw16));
	image = load(xisf_file(geometry(w, h, 1) + " sampleFormat='UInt16' colorSpace='Gray' compression='zlib:" + std::to_string(raw16.size() * 2) + "'", "<ColorFilterArray pattern='GBRG' width='2' height='2'/>", compressed), ".xisf");
	check(image && image->m_pix_format == PIX_FMT_RGB48 && rgb_at(image, 4, 4, 200, 100, 40), "compressed XISF with a ColorFilterArray is debayered");
	delete image;

	check(get_bayer_offsets(PIX_FMT_SRGGB8) == 0x00 && get_bayer_offsets(PIX_FMT_SBGGR16) == 0x11 && get_bayer_offsets(PIX_FMT_SGRBG32) == 0x10 && get_bayer_offsets(PIX_FMT_SGBRGF) == 0x01, "get_bayer_offsets of the four patterns");
	check(create_preview(w, h, PIX_FMT_PJPG, (char *)raw.data(), config()) == nullptr, "a preview of an unknown pixel format is refused");
}

// ---- JPEG and the formats of Qt

static void test_jpeg_and_qt() {
	section("JPEG");
	QImage colour(64, 48, QImage::Format_RGB888);
	colour.fill(QColor(200, 60, 20));
	Bytes jpeg = qt_file(colour, "JPG", 95);
	check(jpeg.size() > 3 && jpeg[0] == 0xFF && jpeg[1] == 0xD8, "Qt writes a JPEG");
	preview_image *image = load(jpeg, ".jpeg");
	check(image && image->width() == 64 && image->height() == 48, "colour JPEG is 64x48");
	QRgb pixel = image ? image->pixel(30, 20) : 0;
	check(near(qRed(pixel), 200, 6) && near(qGreen(pixel), 60, 6) && near(qBlue(pixel), 20, 6), "colour JPEG has its colour, got %d %d %d", qRed(pixel), qGreen(pixel), qBlue(pixel));
	double r = 0, g = 0, b = 0;
	check(image && image->pixel_value(30, 20, r, g, b) == PIX_FMT_RGB24 && near(r, 200, 6), "a pixel of a colour JPEG has the value of its colour");
	delete image;

	QImage grey(64, 48, QImage::Format_Grayscale8);
	grey.fill(QColor(128, 128, 128));
	image = load(qt_file(grey, "JPG", 95), ".jpeg");
	check(image && image->width() == 64 && image->height() == 48, "grey JPEG is 64x48");
	int value = image ? qGray(image->pixel(10, 10)) : -1;
	check(near(value, 128, 4), "grey JPEG has its grey, got %d", value);
	delete image;

	Bytes broken = jpeg;
	for (size_t i = 20; i < broken.size(); i++) broken[i] = (uint8_t)(i * 7);
	check(load(broken, ".jpeg") == nullptr, "broken JPEG is refused");
	broken.resize(200);
	check(load(broken, ".jpeg") == nullptr, "truncated JPEG is refused");

	section("formats of Qt");
	image = load(qt_file(colour, "PNG"), ".png");
	check(image && image->width() == 64 && image->height() == 48 && qRed(image->pixel(3, 3)) == 200, "PNG is shown with its colour");
	delete image;
	image = load(qt_file(colour, "TIFF"), ".tiff");
	check(image && image->width() == 64 && image->height() == 48 && qGreen(image->pixel(3, 3)) == 60, "TIFF is shown with its colour");
	delete image;
	Bytes garbage(1000);
	for (size_t i = 0; i < garbage.size(); i++) garbage[i] = (uint8_t)(i * 13 + 5);
	check(load(garbage, ".png") == nullptr, "data that no format knows is refused");
	check(load(garbage, "") == nullptr, "data that no format knows without a format is refused");
	check(create_preview((unsigned char *)nullptr, 0, ".fits", config()) == nullptr, "no data is refused");
}

// ---- DSLR RAW

static void test_dslr_raw() {
	section("DSLR RAW");
	const int w = 64, h = 48;
	Bytes dng = dng_file(w, h, 40000, 20000, 8000);

	dslr_raw_image_info_s info;
	int rc = dslr_raw_image_info(dng.data(), dng.size(), &info);
	check(rc == 0, "LibRaw reads the DNG, rc = %d", rc);
	check(rc == 0 && !strcmp(info.camera_make, "Test") && info.raw_width == w && info.raw_height == h, "the DNG is from the camera Test and is %dx%d, got '%s' %dx%d", w, h, info.camera_make, info.raw_width, info.raw_height);

	dslr_raw_image_s raw;
	rc = dslr_raw_process_image(dng.data(), dng.size(), &raw);
	check(rc == 0 && raw.debayered && raw.width == w && raw.height == h && raw.colors == 3, "LibRaw debayers the DNG to %dx%d with three colours", w, h);
	check(rc == 0 && !strcmp(raw.bayer_pattern, "RGGB"), "the pattern of the DNG is RGGB, got '%s'", raw.bayer_pattern);
	if (raw.data) free(raw.data);

	preview_image *image = load(dng, ".dng");
	check(image && image->width() == w && image->height() == h && image->m_pix_format == PIX_FMT_RGB48, "DNG is shown as RGB48 of %dx%d", w, h);
	double r = 0, g = 0, b = 0;
	if (image) image->pixel_value(w / 2, h / 2, r, g, b);
	check(r > g && g > b && b > 0, "DNG has more red than green and more green than blue, got %g %g %g", r, g, b);
	delete image;

	Bytes broken = dng;
	broken.resize(200);
	check(dslr_raw_process_image(broken.data(), broken.size(), &raw) != 0, "LibRaw refuses a truncated DNG");
	check(dslr_raw_image_info(dng.data(), dng.size(), nullptr) != 0, "dslr_raw_image_info without a place for the result fails");
}

// ---- stretching

template <typename T> static StretchParams params_of(const std::vector<T> &data, int w, int h, int format, float b = DEFAULT_B, float c = DEFAULT_C) {
	Stretcher stretcher(w, h, format);
	return stretcher.computeParams((const uint8_t *)data.data(), b, c);
}

static void test_stretch() {
	section("stretch");
	const int w = 256, h = 4;

	// with the default parameters the stretch is linear
	std::vector<uint8_t> ramp(w * h);
	for (int i = 0; i < w * h; i++) ramp[i] = i % w;
	QImage out(w, h, QImage::Format_RGB32);
	Stretcher linear(w, h, PIX_FMT_Y8);
	linear.stretch(ramp.data(), &out);
	bool straight = true;
	for (int x = 0; x < w; x++) straight = straight && near(qGray(out.pixel(x, 1)), x, 1);
	check(straight, "the stretch with the default parameters is linear, 100 is %d", qGray(out.pixel(100, 1)));

	QImage half(w / 2, h / 2, QImage::Format_RGB32);
	linear.stretch(ramp.data(), &half, 2);
	check(near(qGray(half.pixel(50, 1)), 100, 1), "the stretch of every second pixel takes the pixel 100 for 50, got %d", qGray(half.pixel(50, 1)));

	StretchParams params;
	params.grey_red.shadows = 0.2;
	params.grey_red.highlights = 0.6;
	linear.setParams(params);
	check(linear.getParams().grey_red.shadows == 0.2f, "the stretcher keeps its parameters");
	linear.stretch(ramp.data(), &out);
	check(grey_at(&out, 40, 0) == 0 && grey_at(&out, 160, 0) == 255 && near(grey_at(&out, 102, 0), 127, 3), "shadows at 0.2 and highlights at 0.6 are black below 51 and white above 153, got %d %d %d", grey_at(&out, 40, 0), grey_at(&out, 160, 0), grey_at(&out, 102, 0));

	// a dark sky with noise: the auto stretch brightens it to about B
	const int W = 200, H = 150;
	std::vector<uint16_t> sky(W * H);
	for (auto &v : sky) v = (uint16_t)(1000 + 20 * gaussian());
	StretchParams auto_params = params_of(sky, W, H, PIX_FMT_Y16);
	check(auto_params.grey_red.shadows > 0 && auto_params.grey_red.shadows < 1000 / 65535.0, "the shadows of a dark sky are under its background, got %g", auto_params.grey_red.shadows);
	check(auto_params.grey_red.highlights == 1 && auto_params.grey_red.midtones < 0.1, "a dark sky has no highlight clip and midtones under 0.1, got %g %g", auto_params.grey_red.highlights, auto_params.grey_red.midtones);
	QImage sky_out(W, H, QImage::Format_RGB32);
	Stretcher sky_stretcher(W, H, PIX_FMT_Y16);
	sky_stretcher.setParams(auto_params);
	sky_stretcher.stretch((const uint8_t *)sky.data(), &sky_out);
	long sum = 0;
	for (int y = 0; y < H; y++) {
		for (int x = 0; x < W; x++) sum += qGray(sky_out.pixel(x, y));
	}
	check(near(sum / (double)(W * H), 0.25 * 255, 15), "the stretched sky is about a quarter of white, got %.1f", sum / (double)(W * H));

	StretchParams brighter = params_of(sky, W, H, PIX_FMT_Y16, 0.4, -2.5);
	check(brighter.grey_red.midtones < auto_params.grey_red.midtones, "a larger B stretches harder");

	// a bright image: the highlights are clipped, not the shadows
	std::vector<uint16_t> bright(W * H);
	for (auto &v : bright) v = (uint16_t)(50000 + 200 * gaussian());
	StretchParams bright_params = params_of(bright, W, H, PIX_FMT_Y16);
	check(bright_params.grey_red.shadows == 0 && bright_params.grey_red.highlights < 1 && bright_params.grey_red.highlights > 50000 / 65535.0, "a bright image has its highlights clipped above its median, got %g %g", bright_params.grey_red.shadows, bright_params.grey_red.highlights);

	std::vector<uint16_t> flat(W * H, 3000);
	StretchParams flat_params = params_of(flat, W, H, PIX_FMT_Y16);
	check(flat_params.grey_red.shadows == 0 && flat_params.grey_red.highlights == 1, "an image of one value is not clipped");

	// every format
	std::vector<uint8_t> sky8(W * H);
	std::vector<uint32_t> sky32(W * H);
	std::vector<float> skyf(W * H);
	for (int i = 0; i < W * H; i++) {
		sky8[i] = sky[i] / 256;
		sky32[i] = sky[i] * 65536u;
		skyf[i] = sky[i] * 65536.0f;
	}
	check(params_of(sky8, W, H, PIX_FMT_Y8).grey_red.midtones < 0.5, "a dark 8-bit sky is brightened");
	check(params_of(sky32, W, H, PIX_FMT_Y32).grey_red.midtones < 0.1, "a dark 32-bit sky is brightened");
	check(params_of(skyf, W, H, PIX_FMT_F32).grey_red.midtones < 0.1, "a dark float sky is brightened");

	// colour: each channel has its own stretch, unless the green one is the reference
	std::vector<uint16_t> rgb(W * H * 3);
	for (int i = 0; i < W * H; i++) {
		rgb[3 * i] = (uint16_t)(2000 + 20 * gaussian());
		rgb[3 * i + 1] = (uint16_t)(1000 + 20 * gaussian());
		rgb[3 * i + 2] = (uint16_t)(500 + 20 * gaussian());
	}
	StretchParams rgb_params = params_of(rgb, W, H, PIX_FMT_RGB48);
	check(rgb_params.grey_red.shadows > rgb_params.green.shadows && rgb_params.green.shadows > rgb_params.blue.shadows, "each colour of a sky has its own shadows");
	QImage rgb_out(W, H, QImage::Format_RGB32);
	Stretcher rgb_stretcher(W, H, PIX_FMT_RGB48);
	rgb_stretcher.setParams(rgb_params);
	rgb_stretcher.stretch((const uint8_t *)rgb.data(), &rgb_out);
	QRgb pixel = rgb_out.pixel(W / 2, H / 2);
	check(near(qRed(pixel), qBlue(pixel), 40), "with a stretch of its own for each colour the sky is about grey, got %d %d %d", qRed(pixel), qGreen(pixel), qBlue(pixel));
	rgb_params.refChannel = &rgb_params.green;
	rgb_stretcher.setParams(rgb_params);
	rgb_stretcher.stretch((const uint8_t *)rgb.data(), &rgb_out);
	pixel = rgb_out.pixel(W / 2, H / 2);
	check(qRed(pixel) > qGreen(pixel) && qGreen(pixel) > qBlue(pixel), "with the stretch of the green for all, a red sky stays red, got %d %d %d", qRed(pixel), qGreen(pixel), qBlue(pixel));

	std::vector<uint8_t> rgb8(W * H * 3);
	std::vector<uint32_t> rgb32(W * H * 3);
	std::vector<float> rgbf(W * H * 3);
	for (int i = 0; i < W * H * 3; i++) {
		rgb8[i] = rgb[i] / 64;
		rgb32[i] = rgb[i] * 65536u;
		rgbf[i] = rgb[i];
	}
	check(params_of(rgb8, W, H, PIX_FMT_RGB24).green.midtones < 0.5, "a dark 8-bit colour sky is brightened");
	check(params_of(rgb32, W, H, PIX_FMT_RGB96).green.midtones < 0.1, "a dark 32-bit colour sky is brightened");
	check(params_of(rgbf, W, H, PIX_FMT_RGBF).green.midtones < 0.5, "a dark float colour sky is brightened");
	for (auto format : { PIX_FMT_RGB24, PIX_FMT_RGB96, PIX_FMT_RGBF }) {
		Stretcher stretcher(W, H, format);
		const void *data = format == PIX_FMT_RGB24 ? (const void *)rgb8.data() : format == PIX_FMT_RGB96 ? (const void *)rgb32.data() : (const void *)rgbf.data();
		stretcher.setParams(stretcher.computeParams((const uint8_t *)data));
		QImage image(W / 3 + 1, H / 3, QImage::Format_RGB32);
		stretcher.stretch((const uint8_t *)data, &image, 3);
		check(qGray(image.pixel(10, 10)) > 0, "a colour sky of format %08x is stretched", format);
	}
	Stretcher unknown(W, H, PIX_FMT_PJPG);
	StretchParams none = unknown.computeParams((const uint8_t *)sky.data());
	check(none.grey_red.shadows == 0 && none.grey_red.highlights == 1 && none.grey_red.midtones == 0.5f, "an unknown format has the parameters of no stretch");

	section("stretch of the preview");
	int last = -1;
	bool brighter_each = true;
	for (int level = PREVIEW_STRETCH_NONE; level < PREVIEW_STRETCH_COUNT; level++) {
		preview_image *image = create_preview(W, H, PIX_FMT_Y16, (char *)sky.data(), config(level));
		int value = grey_at(image, W / 2, H / 2);
		if (level > PREVIEW_STRETCH_SLIGHT && value <= last) brighter_each = false;
		last = value;
		delete image;
	}
	check(brighter_each, "each stretch level of the preview shows the sky brighter");

	preview_image *image = create_preview(W, H, PIX_FMT_RGB48, (char *)rgb.data(), config(PREVIEW_STRETCH_NORMAL, BAYER_PAT_AUTO, COLOR_BALANCE_NONE));
	pixel = image ? image->pixel(W / 2, H / 2) : 0;
	check(qRed(pixel) > qBlue(pixel), "the preview without colour balance keeps a red sky red, got %d %d %d", qRed(pixel), qGreen(pixel), qBlue(pixel));
	stretch_preview(image, config(PREVIEW_STRETCH_NORMAL, BAYER_PAT_AUTO, COLOR_BALANCE_AUTO));
	pixel = image ? image->pixel(W / 2, H / 2) : 0;
	check(near(qRed(pixel), qBlue(pixel), 40), "stretch_preview with colour balance makes the red sky about grey, got %d %d %d", qRed(pixel), qGreen(pixel), qBlue(pixel));
	delete image;
}

// ---- statistics

static void test_stats() {
	section("image statistics");
	std::vector<uint8_t> y8 = { 10, 20, 30, 40 };
	ImageStats stats = imageStats(y8.data(), 2, 2, PIX_FMT_Y8);
	check(stats.channels == 1 && stats.bitdepth == 8, "an 8-bit image has one channel of 8 bits");
	check(stats.grey_red.min == 10 && stats.grey_red.max == 40 && stats.grey_red.mean == 25, "min 10, max 40 and mean 25, got %g %g %g", stats.grey_red.min, stats.grey_red.max, stats.grey_red.mean);
	check(near(stats.grey_red.stddev, sqrt(125.0), 1e-9) && stats.grey_red.mad == 10, "standard deviation sqrt(125) and mean deviation 10, got %g %g", stats.grey_red.stddev, stats.grey_red.mad);
	check(stats.grey_red.histogram[10] == 1 && stats.grey_red.histogram[40] == 1 && stats.grey_red.histogram[0] == 0, "the histogram of an 8-bit image has a bin for each value");

	std::vector<uint16_t> y16 = { 0, 65535, 0, 65535 };
	stats = imageStats((const uint8_t *)y16.data(), 2, 2, PIX_FMT_Y16);
	check(stats.bitdepth == 16 && stats.grey_red.histogram[0] == 2 && stats.grey_red.histogram[255] == 2, "the histogram of a 16-bit image spans 0 to 65535");

	std::vector<uint32_t> y32 = { 1, 2, 3, 4294967295u };
	stats = imageStats((const uint8_t *)y32.data(), 2, 2, PIX_FMT_Y32);
	check(stats.bitdepth == 32 && stats.grey_red.max == 4294967295.0, "a 32-bit image has its maximum");

	std::vector<float> f32 = { 0.5f, 1.0f, 1.5f, 2.0f };
	stats = imageStats((const uint8_t *)f32.data(), 2, 2, PIX_FMT_F32);
	check(stats.bitdepth == -32 && stats.grey_red.mean == 1.25 && stats.grey_red.histogram[255] == 1, "the histogram of a float image spans 0 to its maximum");

	std::vector<uint8_t> rgb24 = { 10, 100, 200, 30, 100, 220, 10, 100, 200, 30, 100, 220 };
	stats = imageStats(rgb24.data(), 2, 2, PIX_FMT_RGB24);
	check(stats.channels == 3 && stats.grey_red.mean == 20 && stats.green.stddev == 0 && stats.blue.min == 200 && stats.blue.max == 220, "a colour image has statistics for each colour");
	check(stats.green.histogram[100] == 4 && stats.blue.histogram[220] == 2, "a colour image has a histogram for each colour");
	check(imageStats(rgb24.data(), 2, 1, PIX_FMT_RGB24).channels == 0, "a colour image of two pixels has no statistics");

	std::vector<uint16_t> rgb48(12, 7);
	check(imageStats((const uint8_t *)rgb48.data(), 2, 2, PIX_FMT_RGB48).bitdepth == 16, "a 16-bit colour image has 16 bits");
	std::vector<uint32_t> rgb96(12, 7);
	check(imageStats((const uint8_t *)rgb96.data(), 2, 2, PIX_FMT_RGB96).bitdepth == 32, "a 32-bit colour image has 32 bits");
	std::vector<float> rgbf = { 1, 2, 3, 4, 5, 6, 1, 2, 3, 4, 5, 6 };
	ImageStats float_stats = imageStats((const uint8_t *)rgbf.data(), 2, 2, PIX_FMT_RGBF);
	check(float_stats.bitdepth == -32 && float_stats.blue.histogram[255] == 2, "a float colour image has its histogram up to its maximum");

	check(imageStats(nullptr, 2, 2, PIX_FMT_Y8).channels == 0, "no image has no statistics");
	check(imageStats(y8.data(), 2, 2, PIX_FMT_SRGGB8).channels == 0, "a mosaic has no statistics");
	check(imageStats(y8.data(), 0, 0, PIX_FMT_Y8).channels == 0, "an empty image has no statistics");

	// the bars are the logarithm of the count, a count of one has no bar
	std::vector<uint8_t> counts = { 10, 10, 10, 10, 50, 50, 90, 200 };
	QImage histogram = makeHistogram(imageStats(counts.data(), 4, 2, PIX_FMT_Y8));
	check(histogram.width() == hist_width && histogram.height() == hist_height, "the histogram is %dx%d", hist_width, hist_height);
	check(qAlpha(histogram.pixel(10, 1)) > 0 && qAlpha(histogram.pixel(11, hist_height - 1)) == 0, "the histogram has a full bar at the most common value 10 and none at 11");
	check(qAlpha(histogram.pixel(50, hist_height - 1)) > 0 && qAlpha(histogram.pixel(50, 0)) == 0, "the histogram has a half bar at 50");
	histogram = makeHistogram(stats);
	check(!histogram.isNull(), "a colour image has a histogram");
	check(makeHistogram(ImageStats()).isNull(), "no statistics have no histogram");
}

// ---- SNR

static void test_snr() {
	section("SNR");
	Field field;
	field.width = 200;
	field.height = 160;
	random_state = 7;
	std::vector<uint16_t> frame = draw(field, { { 100.3, 80.6, 20000 } });

	SNRResult result = calculateSNR((const uint8_t *)frame.data(), field.width, field.height, PIX_FMT_Y16, 102, 82);
	check(result.valid, "a star near the click is measured: %s", result.error_message.c_str());
	// the centre of the pixel x is at x + 0.5, as in the image viewer
	check(near(result.star_x, 100.8, 0.3) && near(result.star_y, 81.1, 0.3), "the star drawn at the pixels 100.3, 80.6 is at 100.8, 81.1, got %.2f, %.2f", result.star_x, result.star_y);
	check(near(result.background_mean, 1000, 10) && near(result.background_stddev, 10, 4), "the background is 1000 with noise 10, got %.1f and %.1f", result.background_mean, result.background_stddev);
	check(result.hfd > 2.5 && result.hfd < 6, "the HFD of a star of sigma 1.8 is about 4.2, got %.2f", result.hfd);
	check(result.snr > 50, "the SNR of the star is high, got %.1f", result.snr);
	check(result.eccentricity < 0.35, "a round star is round, eccentricity %.2f", result.eccentricity);
	check(near(result.peak_value, 20240, 100) && !result.is_saturated, "the peak with the sky is about 20240 and not saturated, got %.0f", result.peak_value);
	check(result.star_pixels > 0 && result.background_pixels > result.star_pixels, "the background has more pixels than the star");

	random_state = 7;
	field.sigma_x = 3.5;
	field.sigma_y = 1.5;
	field.angle = 30;
	frame = draw(field, { { 100.3, 80.6, 20000 } });
	result = calculateSNR((const uint8_t *)frame.data(), field.width, field.height, PIX_FMT_Y16, 100, 80);
	check(result.valid && result.eccentricity > 0.6, "an elongated star has an eccentricity above 0.6, got %.2f", result.eccentricity);
	// the angle is from the Y axis towards the X axis, the overlays draw it rotated by 90 - angle
	check(result.valid && near(result.major_axis_angle, 60, 8), "an elongated star at 30 degrees from the X axis has its major axis at 60 from the Y axis, got %.1f", result.major_axis_angle);

	random_state = 7;
	field = Field();
	field.width = 200;
	field.height = 160;
	field.saturation = 30000;
	frame = draw(field, { { 100, 80, 60000 } });
	result = calculateSNR((const uint8_t *)frame.data(), field.width, field.height, PIX_FMT_Y16, 100, 80);
	check(result.valid && result.is_saturated, "a star clipped at its top is saturated");

	result = calculateSNR((const uint8_t *)frame.data(), field.width, field.height, PIX_FMT_Y16, 30, 130);
	// the detection takes 2 sigma of noise for a star, the SNR of the sky is low then
	check(!result.valid || result.snr < 3, "the sky without a star has no SNR or a low one, got a star at %.1f, %.1f of SNR %.1f, HFD %.2f, peak %.0f, sky %.1f", result.star_x, result.star_y, result.snr, result.hfd, result.peak_value, result.background_mean);
	result = calculateSNR((const uint8_t *)frame.data(), field.width, field.height, PIX_FMT_Y16, 1, 1);
	check(!result.valid, "a click in the corner has no SNR");
	result = calculateSNR((const uint8_t *)frame.data(), field.width, field.height, PIX_FMT_SRGGB16, 100, 80);
	check(!result.valid && result.error_message.find("Unsupported") != std::string::npos, "a mosaic has no SNR: %s", result.error_message.c_str());

	// the other formats
	field = Field();
	field.width = 200;
	field.height = 160;
	random_state = 9;
	frame = draw(field, { { 60, 50, 20000 } });
	std::vector<uint8_t> y8(frame.size());
	std::vector<uint32_t> y32(frame.size());
	std::vector<float> f32(frame.size());
	std::vector<uint8_t> rgb24(frame.size() * 3);
	std::vector<uint16_t> rgb48(frame.size() * 3);
	std::vector<uint32_t> rgb96(frame.size() * 3);
	std::vector<float> rgbf(frame.size() * 3);
	for (size_t i = 0; i < frame.size(); i++) {
		y8[i] = frame[i] / 100;
		y32[i] = frame[i] * 1000u;
		f32[i] = frame[i] / 65535.0f;
		for (int c = 0; c < 3; c++) {
			rgb24[3 * i + c] = frame[i] / 100;
			rgb48[3 * i + c] = frame[i];
			rgb96[3 * i + c] = frame[i];
			rgbf[3 * i + c] = frame[i];
		}
	}
	struct {
		const char *name;
		const void *data;
		int format;
	} formats[] = {
		{ "Y8", y8.data(), PIX_FMT_Y8 }, { "Y32", y32.data(), PIX_FMT_Y32 }, { "F32", f32.data(), PIX_FMT_F32 },
		{ "RGB24", rgb24.data(), PIX_FMT_RGB24 }, { "RGB48", rgb48.data(), PIX_FMT_RGB48 },
		{ "RGB96", rgb96.data(), PIX_FMT_RGB96 }, { "RGBF", rgbf.data(), PIX_FMT_RGBF },
	};
	for (auto &format : formats) {
		result = calculateSNR((const uint8_t *)format.data, field.width, field.height, format.format, 61, 51);
		check(result.valid && near(result.star_x, 60.5, 0.3) && near(result.star_y, 50.5, 0.3), "the star of a %s image is at 60.5, 50.5, got %.2f, %.2f", format.name, result.star_x, result.star_y);
	}

	// the same star has the same SNR in any format with the same values
	const SNRResult mono = calculateSNR((const uint8_t *)frame.data(), field.width, field.height, PIX_FMT_Y16, 61, 51);
	std::vector<float> adu(frame.begin(), frame.end());
	const SNRResult same[] = {
		calculateSNR((const uint8_t *)f32.data(), field.width, field.height, PIX_FMT_F32, 61, 51),
		calculateSNR((const uint8_t *)adu.data(), field.width, field.height, PIX_FMT_F32, 61, 51),
		calculateSNR((const uint8_t *)rgbf.data(), field.width, field.height, PIX_FMT_RGBF, 61, 51),
		calculateSNR((const uint8_t *)rgb48.data(), field.width, field.height, PIX_FMT_RGB48, 61, 51),
	};
	const char *names[] = { "float image of 0 to 1", "float image in ADU", "colour float image in ADU", "colour image" };
	for (int i = 0; i < 4; i++) {
		const double unit = i == 0 ? 65535 : 1;
		check(near(same[i].snr, mono.snr, 0.1 * mono.snr) && near(same[i].hfd, mono.hfd, 0.01), "a %s has the SNR %.1f of %.1f", names[i], same[i].snr, mono.snr);
		check(near(same[i].signal_stddev * unit, mono.signal_stddev, 0.02 * mono.signal_stddev), "the error of the signal of a %s is %.2f of %.2f", names[i], same[i].signal_stddev * unit, mono.signal_stddev);
	}

	// one saturated colour is enough
	for (size_t i = 0; i < frame.size(); i++) rgb48[3 * i] = std::min<int>(frame[i], 12000);
	result = calculateSNR((const uint8_t *)rgb48.data(), field.width, field.height, PIX_FMT_RGB48, 61, 51);
	check(result.valid && result.is_saturated, "a star with one saturated colour is saturated");
}

// ---- the image inspector

static double sigma_left_large(double x, double) {
	return x < 300 ? 2.0 : 1.2;
}

static void test_inspector() {
	section("image inspector");
	Field field;
	field.width = 600;
	field.height = 450;
	random_state = 11;
	std::vector<Star> stars = star_list(220, field.width, field.height, 12);
	std::vector<uint16_t> frame = draw(field, stars);
	preview_image *image = preview_of(field, frame);

	ImageInspector inspector;
	InspectionResult result = inspector.inspect(*image);
	check(result.error_message.empty(), "the inspector inspects a star field: %s", result.error_message.c_str());
	check(result.dirs.size() == 8 && result.detected_dirs.size() == 8 && result.used_dirs.size() == 8, "the inspector has 8 directions");
	bool all = result.dirs.size() == 8;
	for (size_t i = 0; i < result.dirs.size(); i++) all = all && result.used_dirs[i] > 0 && near(result.dirs[i], 4.2, 1.2);
	check(all, "the stars of each direction have the HFD of a star of sigma 1.8, about 4.2");
	check(result.center_used > 0 && near(result.center_hfd, 4.2, 1.2), "the stars of the centre have about 4.2, got %.2f of %d", result.center_hfd, result.center_used);
	check(result.used_points.size() == result.used_radii.size() && result.used_points.size() > 20, "the inspector gives the stars it used, %zu", result.used_points.size());
	check(result.cell_eccentricity.size() == 25 && result.cell_major_angle.size() == 25, "the inspector has the eccentricity of each of 5x5 cells");
	delete image;

	result = inspector.inspect(*(image = preview_of(field, frame)), 3, 3, 5);
	check(result.error_message.empty() && result.cell_eccentricity.size() == 9, "the inspector with a 3x3 grid has 9 cells");
	delete image;

	// larger stars on the left
	field.sigma_at = sigma_left_large;
	random_state = 11;
	frame = draw(field, stars);
	image = preview_of(field, frame);
	result = inspector.inspect(*image);
	double low = 1e9, high = 0;
	for (double hfd : result.dirs) {
		if (hfd > 0) {
			low = std::min(low, hfd);
			high = std::max(high, hfd);
		}
	}
	check(high > 1.25 * low, "the inspector finds the stars of one side larger, %.2f and %.2f", low, high);
	delete image;

	// elongated stars
	field.sigma_at = nullptr;
	field.sigma_x = 3;
	field.sigma_y = 1.4;
	field.angle = 60;
	random_state = 11;
	frame = draw(field, stars);
	image = preview_of(field, frame);
	result = inspector.inspect(*image);
	int elongated = 0;
	for (size_t i = 0; i < result.cell_eccentricity.size(); i++) {
		if (result.cell_eccentricity[i] > 0.5 && near(result.cell_major_angle[i], 30, 15)) elongated++;
	}
	check(elongated >= 5, "the cells of stars elongated at 60 degrees from the X axis have them at 30 from the Y axis, %d cells", elongated);
	delete image;

	// colour
	field = Field();
	field.width = 600;
	field.height = 450;
	random_state = 11;
	frame = draw(field, stars);
	std::vector<uint16_t> rgb(frame.size() * 3);
	for (size_t i = 0; i < frame.size(); i++) rgb[3 * i] = rgb[3 * i + 1] = rgb[3 * i + 2] = frame[i];
	image = create_preview(field.width, field.height, PIX_FMT_RGB48, (char *)rgb.data(), config());
	result = inspector.inspect(*image);
	check(result.error_message.empty() && result.center_used > 0, "the inspector inspects a colour star field: %s", result.error_message.c_str());
	delete image;

	// nothing to inspect
	std::vector<uint16_t> empty(field.width * field.height, 1000);
	image = preview_of(field, empty);
	result = inspector.inspect(*image);
	int detected = result.center_detected;
	for (int count : result.detected_dirs) detected += count;
	check(detected == 0, "the inspector finds no stars in an empty sky");
	delete image;
	preview_image no_data(10, 10, QImage::Format_RGB32);
	result = inspector.inspect(no_data);
	check(!result.error_message.empty(), "the inspector refuses an image without data: %s", result.error_message.c_str());
	InspectorConfig inspector_config;
	inspector_config.grid_x = 7;
	inspector.setConfig(inspector_config);
	check(inspector.config().grid_x == 7, "the inspector keeps its configuration");
}

// ---- the accuracy of the inspector and of the SNR on stars of a known size

struct Sky {
	int width = 1500;
	int height = 1000;
	double level = 1000;
	double gradient = 0;       // from the left to the right edge
	double noise = 10;
	double hfd_left = 4;       // of the stars at the left and at the right edge
	double hfd_right = 4;
	double axes = 1;           // minor to major axis
	double angle = 0;          // of the major axis from the X axis, degrees
	double flux = 60000;
	bool ring = false;         // defocused stars of a telescope with a secondary mirror
	int hot_pixels = 0;
};

static std::vector<uint16_t> draw_sky(const Sky &sky, const std::vector<Star> &stars) {
	std::vector<double> frame(sky.width * sky.height);
	for (int y = 0; y < sky.height; y++) {
		for (int x = 0; x < sky.width; x++) frame[y * sky.width + x] = sky.level + sky.gradient * x / sky.width + sky.noise * gaussian();
	}
	const double a = sky.angle * M_PI / 180, axes = sqrt(sky.axes);
	for (const Star &star : stars) {
		const double hfr = (sky.hfd_left + (sky.hfd_right - sky.hfd_left) * star.x / sky.width) / 2;
		const double sigma = hfr / 1.17741, outer = hfr / sqrt(0.58), inner = 0.4 * outer;
		const int radius = (int)ceil(4.5 * hfr + 2);
		// 5x5 points in a pixel
		for (int y = std::max(0, (int)star.y - radius); y <= std::min(sky.height - 1, (int)star.y + radius); y++) {
			for (int x = std::max(0, (int)star.x - radius); x <= std::min(sky.width - 1, (int)star.x + radius); x++) {
				double value = 0;
				for (int k = 0; k < 25; k++) {
					const double dx = x + (k % 5 - 2) / 5.0 - star.x, dy = y + (k / 5 - 2) / 5.0 - star.y;
					const double u = (cos(a) * dx + sin(a) * dy) * axes, v = (-sin(a) * dx + cos(a) * dy) / axes;
					const double r2 = u * u + v * v;
					if (sky.ring) value += r2 < outer * outer && r2 > inner * inner ? 1 / (M_PI * (outer * outer - inner * inner)) : 0;
					else value += exp(-r2 / (2 * sigma * sigma)) / (2 * M_PI * sigma * sigma);
				}
				frame[y * sky.width + x] += star.flux * value / 25;
			}
		}
	}
	for (int i = 0; i < sky.hot_pixels; i++) {
		const int x = (int)(uniform() * sky.width), y = (int)(uniform() * sky.height);
		frame[y * sky.width + x] += 500 + 20000 * uniform();
	}
	std::vector<uint16_t> result(frame.size());
	for (size_t i = 0; i < frame.size(); i++) result[i] = (uint16_t)std::max(0.0, std::min(65535.0, frame[i] + 0.5));
	return result;
}

static std::vector<Star> sky_stars(const Sky &sky, int count, double distance) {
	std::vector<Star> stars;
	for (int i = 0; i < 100000 && (int)stars.size() < count; i++) {
		Star star = { uniform() * sky.width, uniform() * sky.height, sky.flux * (0.3 + 1.7 * uniform()) };
		bool apart = true;
		for (const Star &other : stars) apart = apart && hypot(star.x - other.x, star.y - other.y) > distance;
		if (apart) stars.push_back(star);
	}
	return stars;
}

static InspectionResult inspect_sky(const Sky &sky, const std::vector<Star> &stars, int threads = 0) {
	std::vector<uint16_t> frame = draw_sky(sky, stars);
	preview_image *image = create_preview(sky.width, sky.height, PIX_FMT_Y16, (char *)frame.data(), config());
	InspectorConfig inspector_config;
	inspector_config.threads = threads;
	InspectionResult result = ImageInspector(inspector_config).inspect(*image);
	delete image;
	return result;
}

static const int direction_cells[8] = { 2, 4, 14, 24, 22, 20, 10, 0 };

// the largest difference of the HFD of the 9 cells from the true one, relative
static double hfd_error(const InspectionResult &result, const Sky &sky) {
	if (!result.error_message.empty() || result.dirs.size() != 8) return 1e9;
	double error = 0;
	for (int i = -1; i < 8; i++) {
		const int column = i < 0 ? 2 : direction_cells[i] % 5;
		const double expected = sky.hfd_left + (sky.hfd_right - sky.hfd_left) * (column + 0.5) / 5;
		error = std::max(error, fabs((i < 0 ? result.center_hfd : result.dirs[i]) / expected - 1));
	}
	return error;
}

static void test_inspector_accuracy() {
	section("accuracy of the image inspector");
	// the size, a pixel makes the small stars larger
	for (double hfd : { 3.0, 4.0, 6.0, 8.0, 12.0, 16.0 }) {
		Sky sky;
		sky.hfd_left = sky.hfd_right = hfd;
		sky.flux = 30000 * hfd;
		random_state = 21;
		std::vector<Star> stars = sky_stars(sky, 300, 20 + 3 * hfd);
		InspectionResult result = inspect_sky(sky, stars);
		const double error = hfd_error(result, sky);
		check(error < 0.08, "stars of HFD %.0f are measured in all cells, the largest error is %.1f%%, the centre %.2f of %d stars", hfd, 100 * error, result.center_hfd, result.center_used);
	}
	for (double hfd : { 8.0, 14.0 }) {
		Sky sky;
		sky.ring = true;
		sky.hfd_left = sky.hfd_right = hfd;
		sky.flux = 40000 * hfd;
		random_state = 22;
		std::vector<Star> stars = sky_stars(sky, 300, 20 + 3 * hfd);
		InspectionResult result = inspect_sky(sky, stars);
		double eccentricity = 0;
		for (double e : result.cell_eccentricity) eccentricity = std::max(eccentricity, e);
		check(hfd_error(result, sky) < 0.06, "defocused rings of HFD %.0f are whole stars, the largest error is %.1f%%", hfd, 100 * hfd_error(result, sky));
		check(eccentricity < 0.35, "defocused rings are round, %.2f", eccentricity);
	}

	// the level of the sky and its gradient do not change anything
	Sky sky;
	random_state = 23;
	const std::vector<Star> stars = sky_stars(sky, 400, 25);
	random_state = 24;
	const InspectionResult reference = inspect_sky(sky, stars);
	check(hfd_error(reference, sky) < 0.05, "the reference field is measured, the error is %.1f%%", 100 * hfd_error(reference, sky));
	for (double level : { 100.0, 10000.0, 30000.0 }) {
		Sky other = sky;
		other.level = level;
		random_state = 24;
		InspectionResult result = inspect_sky(other, stars);
		check(hfd_error(result, sky) < 0.05 && abs(result.center_used - reference.center_used) <= 1, "a sky of %.0f has the same stars, %d and %d in the centre", level, result.center_used, reference.center_used);
	}
	Sky other = sky;
	other.gradient = 3000;
	random_state = 24;
	InspectionResult result = inspect_sky(other, stars);
	check(hfd_error(result, sky) < 0.05 && result.used_points.size() > 0.9 * reference.used_points.size(), "a sky gradient keeps the stars, %zu of %zu", result.used_points.size(), reference.used_points.size());

	// the shape
	for (double axes : { 1.0, 0.9, 0.8, 0.6 }) {
		other = sky;
		other.axes = axes;
		other.angle = 30;
		random_state = 24;
		result = inspect_sky(other, stars);
		const double expected = sqrt(1 - axes * axes);
		bool good = result.error_message.empty(), direction = good;
		double worst = 0;
		for (int i = -1; good && i < 8; i++) {
			const int cell = i < 0 ? 12 : direction_cells[i];
			const double e = result.cell_eccentricity[cell];
			if (fabs(e - expected) > fabs(worst - expected) || i < 0) worst = e;
			direction = direction && near(result.cell_major_angle[cell], 60, 12);
		}
		if (axes == 1.0) check(good && worst < 0.25, "round stars are round in all cells, at most %.2f", worst);
		else check(good && near(worst, expected, 0.06) && direction, "stars with axes 1:%.1f have the eccentricity %.2f and the direction, the worst is %.2f", axes, expected, worst);
	}

	// tilt
	other = sky;
	other.hfd_left = 3.5;
	other.hfd_right = 4.0;
	random_state = 24;
	result = inspect_sky(other, stars);
	check(hfd_error(result, other) < 0.05 && result.dirs[6] + 0.25 < result.dirs[2] && result.dirs[6] < result.center_hfd && result.center_hfd < result.dirs[2],
		"a small tilt is seen, %.2f at the left, %.2f in the centre, %.2f at the right", result.dirs[6], result.center_hfd, result.dirs[2]);
	check(result.dirs_error.size() == 8 && result.dirs_error[2] > 0 && result.dirs_error[2] < 0.15, "the error of the HFD is known, %.3f", result.dirs_error[2]);

	// cells without stars or with a few do not stop the others
	std::vector<Star> some;
	int few = 0;
	for (const Star &star : stars) {
		const bool top = star.y < 220;
		if (top && star.x < 320) continue;
		if (top && star.x > 1180 && star.x < 1470 && star.y > 30 && star.y < 180 && few++ >= 2) continue;
		if (top && star.x > 1180 && !(star.x < 1470 && star.y > 30 && star.y < 180)) continue;
		some.push_back(star);
	}
	random_state = 24;
	result = inspect_sky(sky, some);
	check(result.error_message.empty() && result.dirs[7] == 0 && result.used_dirs[7] == 0, "a cell without stars has no HFD: %s", result.error_message.c_str());
	check(result.error_message.empty() && result.used_dirs[1] > 0 && result.used_dirs[1] < 4 && near(result.dirs[1], 4, 0.4) && result.cell_eccentricity[4] == 0,
		"a cell with %d stars has a HFD and no eccentricity", result.error_message.empty() ? result.used_dirs[1] : -1);
	check(result.error_message.empty() && near(result.center_hfd, 4, 0.2) && result.cell_eccentricity[12] > 0, "the other cells are measured");
	random_state = 24;
	result = inspect_sky(sky, std::vector<Star>());
	check(!result.error_message.empty(), "noise has no stars: %s", result.error_message.c_str());
	random_state = 24;
	other = sky;
	other.hot_pixels = 3000;
	result = inspect_sky(other, std::vector<Star>());
	check(!result.error_message.empty(), "hot pixels are not stars: %s", result.error_message.c_str());
	random_state = 24;
	result = inspect_sky(other, stars);
	check(hfd_error(result, sky) < 0.07, "hot pixels do not change the HFD, the largest error is %.1f%%", 100 * hfd_error(result, sky));

	// any number of threads
	random_state = 24;
	const InspectionResult one = inspect_sky(sky, stars, 1);
	random_state = 24;
	const InspectionResult many = inspect_sky(sky, stars, 7);
	check(one.dirs == many.dirs && one.center_hfd == many.center_hfd && one.cell_eccentricity == many.cell_eccentricity && one.cell_major_angle == many.cell_major_angle &&
		one.used_points == many.used_points && one.rejected_points == many.rejected_points, "one and seven threads give the same result");

	// float images with pixels that are not numbers, 8-bit and colour
	random_state = 24;
	const std::vector<uint16_t> frame = draw_sky(sky, stars);
	std::vector<float> f32(frame.size());
	std::vector<uint8_t> y8(frame.size());
	std::vector<uint16_t> rgb(frame.size() * 3);
	for (size_t i = 0; i < frame.size(); i++) {
		f32[i] = i % 5003 == 0 ? NAN : frame[i] / 65535.0f;
		y8[i] = std::min(255, frame[i] / 32);
		rgb[3 * i] = rgb[3 * i + 1] = rgb[3 * i + 2] = frame[i] / 2;
	}
	struct { const char *name; void *data; int format; } formats[] = { { "float", f32.data(), PIX_FMT_F32 }, { "8-bit", y8.data(), PIX_FMT_Y8 }, { "colour", rgb.data(), PIX_FMT_RGB48 } };
	for (auto &format : formats) {
		preview_image *image = create_preview(sky.width, sky.height, format.format, (char *)format.data, config());
		result = ImageInspector().inspect(*image);
		check(hfd_error(result, sky) < 0.08, "the stars of a %s image are measured, the largest error is %.1f%% %s", format.name, 100 * hfd_error(result, sky), result.error_message.c_str());
		delete image;
	}
}

// images without stars, or with other things than stars
static void test_inspector_false_stars() {
	section("false stars in the image inspector");
	const int width = 1500, height = 1000;
	auto inspect = [&](const std::vector<uint16_t> &data, int format) {
		preview_image *image = create_preview(width, height, format, (char *)data.data(), config());
		InspectionResult result = ImageInspector().inspect(*image);
		delete image;
		return result;
	};

	// Most of the pixels have the same value and a few are one step brighter, as in a short exposure with a
	// 12-bit camera. The median deviation of such noise is 0.
	for (double part : { 0.02, 0.1, 0.3 }) {
		random_state = 51;
		std::vector<uint16_t> mono(width * height);
		for (uint16_t &value : mono) value = uniform() < part ? 32 : 16;
		InspectionResult result = inspect(mono, PIX_FMT_Y16);
		check(!result.error_message.empty(), "%.0f%% of the pixels a step brighter are not stars, %zu found", 100 * part, result.used_points.size());
		// the same debayered, the noise of the neighbours is not independent
		result = inspect(mono, PIX_FMT_SRGGB16);
		check(!result.error_message.empty(), "the same in a debayered image are not stars, %zu found", result.used_points.size());
	}
	random_state = 52;
	std::vector<uint16_t> noise(width * height);
	for (uint16_t &value : noise) value = (uint16_t)(1000 + 30 * gaussian());
	InspectionResult result = inspect(noise, PIX_FMT_SRGGB16);
	check(!result.error_message.empty(), "the noise of a debayered image is not stars, %zu found", result.used_points.size());

	// hot pixels of a colour camera, alone and with stars
	for (bool with_stars : { false, true }) {
		Sky sky;
		sky.hfd_left = sky.hfd_right = 6;
		sky.hot_pixels = 800;
		random_state = 53;
		std::vector<Star> stars = with_stars ? sky_stars(sky, 350, 30) : std::vector<Star>();
		result = inspect(draw_sky(sky, stars), PIX_FMT_SRGGB16);
		if (with_stars) check(hfd_error(result, sky) < 0.1, "hot pixels of a debayered image do not change the HFD of its stars, the largest error is %.1f%%", 100 * hfd_error(result, sky));
		else check(!result.error_message.empty(), "hot pixels of a debayered image are not stars, %zu found", result.used_points.size());
	}

	// stars with light in one colour only, the others are cut at zero
	{
		Sky sky;
		sky.hfd_left = sky.hfd_right = 3;
		random_state = 56;
		const std::vector<uint16_t> frame = draw_sky(sky, sky_stars(sky, 400, 25));
		std::vector<uint16_t> red(frame.size(), 0);
		for (int y = 0; y < height; y += 2) {
			for (int x = 0; x < width; x += 2) red[y * width + x] = frame[y * width + x] - 900;
		}
		result = inspect(red, PIX_FMT_SRGGB16);
		check(result.error_message.empty() && result.used_points.size() > 60, "red stars are not hot pixels, %zu found", result.used_points.size());
	}

	// stars on a coarse sky are still found
	Sky sky;
	random_state = 54;
	std::vector<Star> stars = sky_stars(sky, 400, 25);
	std::vector<uint16_t> frame = draw_sky(sky, stars);
	for (uint16_t &value : frame) value = value / 64 * 64;
	result = inspect(frame, PIX_FMT_Y16);
	check(hfd_error(result, sky) < 0.08, "the stars of an image with steps larger than its noise are measured, the largest error is %.1f%%", 100 * hfd_error(result, sky));

	// two stars in each cell are enough for the HFD
	sky.hfd_left = sky.hfd_right = 5;
	stars.clear();
	for (int y = 0; y < 5; y++) {
		for (int x = 0; x < 5; x++) {
			stars.push_back({ 90.0 + 300 * x, 70.0 + 200 * y, 60000 });
			stars.push_back({ 210.0 + 300 * x, 130.0 + 200 * y, 50000 });
		}
	}
	stars.push_back({ 450, 300, 200000 }); // the brightest star is never used, it may be saturated
	random_state = 55;
	result = inspect(draw_sky(sky, stars), PIX_FMT_Y16);
	check(hfd_error(result, sky) < 0.05 && result.center_used == 2, "two stars in a cell are measured, the largest error is %.1f%%", 100 * hfd_error(result, sky));
}

static void test_snr_accuracy() {
	section("accuracy of the SNR");
	Sky sky;
	sky.width = 300;
	sky.height = 300;
	const double x = 150.3, y = 149.8;
	for (double hfd : { 3.0, 4.0, 8.0, 14.0, 24.0 }) {
		sky.hfd_left = sky.hfd_right = hfd;
		random_state = 31;
		const double flux = 20000 * hfd;
		std::vector<uint16_t> frame = draw_sky(sky, { { x, y, flux } });
		SNRResult result = calculateSNR((const uint8_t *)frame.data(), sky.width, sky.height, PIX_FMT_Y16, x + 2, y - 1);
		check(result.valid && near(result.hfd, hfd, 0.08 * hfd), "a star of HFD %.0f has %.2f", hfd, result.hfd);
		check(result.valid && near(result.star_x, x + 0.5, 0.2) && near(result.star_y, y + 0.5, 0.2), "its centre is at %.2f, %.2f", result.star_x, result.star_y);
		check(result.valid && near(result.total_flux, flux, 0.08 * flux), "its flux is %.0f of %.0f", result.total_flux, flux);
		check(result.valid && near(result.background_mean, 1000, 3), "its sky is %.1f", result.background_mean);
		// the noise of the star and of the sky in the aperture
		const double expected = flux / sqrt(flux + result.star_pixels * sky.noise * sky.noise);
		check(result.valid && near(result.snr, expected, 0.1 * expected), "its SNR is %.1f of %.1f", result.snr, expected);
		check(result.valid && result.eccentricity < 0.3, "it is round, %.2f", result.eccentricity);
	}

	// the same star on any sky
	sky.hfd_left = sky.hfd_right = 4;
	double first = 0;
	for (double level : { 100.0, 1000.0, 10000.0, 40000.0 }) {
		sky.level = level;
		random_state = 32;
		std::vector<uint16_t> frame = draw_sky(sky, { { x, y, 8000 } });
		SNRResult result = calculateSNR((const uint8_t *)frame.data(), sky.width, sky.height, PIX_FMT_Y16, x, y);
		if (first == 0) first = result.snr;
		check(result.valid && near(result.snr, first, 0.02 * first) && near(result.hfd, 4, 0.4) && !result.is_saturated, "a star on a sky of %.0f has the SNR %.1f and the HFD %.2f", level, result.snr, result.hfd);
	}

	sky.level = 1000;
	sky.axes = 0.8;
	sky.angle = 30;
	random_state = 33;
	std::vector<uint16_t> frame = draw_sky(sky, { { x, y, 100000 } });
	SNRResult result = calculateSNR((const uint8_t *)frame.data(), sky.width, sky.height, PIX_FMT_Y16, x, y);
	check(result.valid && near(result.eccentricity, 0.6, 0.05) && near(result.major_axis_angle, 60, 6), "a star with axes 1:0.8 has the eccentricity 0.6, got %.2f at %.0f", result.eccentricity, result.major_axis_angle);

	// a star near the corner, and clicks on the sky
	sky.axes = 1;
	random_state = 34;
	frame = draw_sky(sky, { { 9, 7, 50000 } });
	result = calculateSNR((const uint8_t *)frame.data(), sky.width, sky.height, PIX_FMT_Y16, 9, 7);
	check(result.valid && near(result.hfd, 4, 0.5), "a star near the corner has the HFD %.2f", result.hfd);
	int found = 0, clicks = 0;
	for (int cy = 40; cy < 300; cy += 20) {
		for (int cx = 40; cx < 300; cx += 20) {
			result = calculateSNR((const uint8_t *)frame.data(), sky.width, sky.height, PIX_FMT_Y16, cx, cy);
			clicks++;
			if (result.valid && result.snr > 5) found++;
		}
	}
	check(found == 0, "%d of %d clicks on the sky find a star", found, clicks);
}

static SNRResult snr_of_sky(const Sky &sky, const std::vector<Star> &stars, int format, double x, double y) {
	std::vector<uint16_t> frame = draw_sky(sky, stars);
	preview_image *image = create_preview(sky.width, sky.height, format, (char *)frame.data(), config());
	SNRResult result = calculateSNR((const uint8_t *)image->m_raw_data, sky.width, sky.height, image->m_pix_format, x, y);
	delete image;
	return result;
}

static void test_snr_colour_and_close_stars() {
	section("SNR of debayered images and of close stars");
	Sky sky;
	sky.width = sky.height = 200;
	sky.noise = 30;
	sky.hfd_left = sky.hfd_right = 5;
	const double x = 100.3, y = 99.8;

	// the shown SNR is the one of the flux measured many times
	for (int format : { PIX_FMT_Y16, PIX_FMT_SRGGB16 }) {
		const char *name = format == PIX_FMT_Y16 ? "monochrome" : "debayered";
		random_state = 61;
		double sum = 0, squares = 0, snr = 0, hfd = 0;
		const int count = 100;
		for (int i = 0; i < count; i++) {
			const SNRResult result = snr_of_sky(sky, { { x, y, 40000 } }, format, x, y);
			sum += result.total_flux / count;
			squares += result.total_flux * result.total_flux / count;
			snr += result.snr / count;
			hfd += result.hfd / count;
		}
		const double scatter = sqrt(squares - sum * sum + sum);  // the drawn star has no photon noise
		check(near(sum, 40000, 1200), "the flux of a star of a %s image is %.0f of 40000", name, sum);
		check(near(snr, sum / scatter, 0.25 * snr), "the SNR of a star of a %s image is %.1f, %.1f from the scatter of its flux", name, snr, sum / scatter);
		check(near(hfd, 5, 0.5), "the HFD of a star of a %s image is %.2f of 5", name, hfd);

		// a star with another one in the aperture, and the same star alone
		int close = 0, alone = 0, defocused = 0;
		for (int i = 0; i < 20; i++) {
			close += snr_of_sky(sky, { { x, y, 60000 }, { x + 7, y + 5, 20000 } }, format, x, y).has_close_star;
			alone += snr_of_sky(sky, { { x, y, 1000.0 * (i + 3) * (i + 3) } }, format, x, y).has_close_star;
			Sky ring = sky;
			ring.ring = true;
			ring.hfd_left = ring.hfd_right = 14;
			defocused += snr_of_sky(ring, { { x, y, 200000 } }, format, x, y).has_close_star;
		}
		check(close == 20, "a close star in a %s image is found in %d of 20", name, close);
		check(alone == 0, "a star alone in a %s image has a close star in %d of 20", name, alone);
		check(defocused == 0, "a defocused star in a %s image has a close star in %d of 20", name, defocused);
	}
}

// ---- the place of the SNR overlay in the viewer

static void test_snr_overlay() {
	section("SNR overlay");
	Sky sky;
	sky.width = 400;
	sky.height = 300;
	random_state = 71;
	const std::vector<Star> stars = { { 25, 25, 50000 }, { 375, 25, 50000 }, { 25, 275, 50000 }, { 375, 275, 50000 }, { 200, 150, 50000 }, { 200, 20, 50000 }, { 20, 150, 50000 } };
	std::vector<uint16_t> frame = draw_sky(sky, stars);
	preview_image *image = create_preview(sky.width, sky.height, PIX_FMT_Y16, (char *)frame.data(), config());

	for (const QSize &size : { QSize(900, 640), QSize(600, 450), QSize(420, 320) }) {
		ImageViewer viewer;
		viewer.resize(size);
		viewer.enableSNRMode(true);
		viewer.show();
		QCoreApplication::processEvents();
		emit viewer.setImage(*image);
		QGraphicsView *view = viewer.findChild<QGraphicsView *>();
		SNROverlay *overlay = viewer.findChild<SNROverlay *>();
		int outside = 0, over = 0, count = 0;
		for (int zoom = 0; zoom < 10; zoom++) {
			if (zoom == 0) viewer.zoomFit();
			else if (zoom == 1) viewer.zoomOriginal();
			else viewer.zoomIn();
			for (const Star &star : stars) {
				view->centerOn(star.x, star.y);
				viewer.calculateAndShowSNR(star.x, star.y);
				QCoreApplication::processEvents();
				const QRect place = overlay->geometry();
				count++;
				if (!overlay->isVisible() || !view->viewport()->geometry().contains(place)) outside++;
				if (place.contains(view->mapFromScene(QPointF(star.x, star.y)) + view->viewport()->pos())) over++;
			}
		}
		check(outside == 0, "the overlay is in the view of %dx%d, outside %d of %d", size.width(), size.height(), outside, count);
		if (size.width() > 420) check(over == 0, "the overlay is not over the star in a window of %dx%d, over it %d of %d", size.width(), size.height(), over, count);

		// it goes with the star and with the click
		auto distance = [&](double x, double y) { return overlay->pos() - view->mapFromScene(QPointF(x, y)); };
		if (size.width() == 900) {
			viewer.zoomOriginal();
			viewer.calculateAndShowSNR(200, 150);
			QCoreApplication::processEvents();
			const QPoint before = distance(200, 150);
			viewer.resize(800, 560);
			QCoreApplication::processEvents();
			check(distance(200, 150) == before, "the overlay follows the star when the window is resized");

			viewer.calculateAndShowSNR(100, 100);
			QCoreApplication::processEvents();
			const QPoint click = distance(100, 100);
			viewer.zoomIn();
			QCoreApplication::processEvents();
			const QPoint moved = distance(100, 100) - click;
			check(overlay->isVisible() && moved.manhattanLength() <= 2, "the message without a star follows the click when the image is zoomed");
			viewer.zoomFit();
			viewer.calculateAndShowSNR(398, 200);
			QCoreApplication::processEvents();
			check(view->viewport()->geometry().contains(overlay->geometry()), "the message near the edge is not cut");
			viewer.enableSNRMode(false);
			check(!overlay->isVisible(), "the overlay is hidden when the SNR is switched off");
		}
	}
	delete image;
}

// ---- the overlay of the inspector when the images change fast

static bool overlay_finishes(ImageInspectorOverlay &overlay) {
	QElapsedTimer timer;
	timer.start();
	while (overlay.isBusy() && timer.elapsed() < 5000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
	return !overlay.isBusy();
}

static void test_inspector_overlay() {
	section("overlay of the image inspector");
	Sky sky;
	random_state = 41;
	std::vector<uint16_t> frame = draw_sky(sky, sky_stars(sky, 400, 25));
	preview_image *image = create_preview(sky.width, sky.height, PIX_FMT_Y16, (char *)frame.data(), config());
	ImageInspectorOverlay overlay;
	overlay.resize(600, 400);
	overlay.runInspection(*image);
	check(overlay.isBusy() && !overlay.hasResult(), "the overlay is busy while the image is analyzed");
	check(overlay_finishes(overlay) && overlay.hasResult(), "the overlay shows the result");

	// the first inspection is done but its signal is handled after the second one is started
	overlay.runInspection(*image);
	QThreadPool::globalInstance()->waitForDone();
	overlay.runInspection(*image);
	check(overlay_finishes(overlay) && overlay.hasResult(), "the result is shown if the previous inspection ends after the image is changed");

	// as the viewer does it, with any time between the images
	bool shown = true;
	for (int delay = 0; delay < 12; delay++) {
		for (int i = 0; i < 8; i++) {
			overlay.clearInspection();
			overlay.runInspection(*image);
			QThread::msleep(delay * i);
			if (i % 2) QCoreApplication::processEvents();
		}
		shown = overlay_finishes(overlay) && overlay.hasResult() && shown;
	}
	check(shown, "the result of the last image is shown when the images change fast");

	overlay.runInspection(*image);
	overlay.clearInspection();
	check(!overlay.isBusy() && !overlay.hasResult(), "a cleared overlay is empty and not busy");
	QThreadPool::globalInstance()->waitForDone();
	QCoreApplication::processEvents();
	check(!overlay.hasResult(), "the result of a cleared inspection is not shown");
	delete image;
}

// ---- the live stacker

// the mean of the stack at the stars of the reference frame against the peak of the stars
static double sharpness(const preview_image *stack, const std::vector<Star> &stars, const Field &field) {
	double sum = 0, peaks = 0;
	for (const Star &star : stars) {
		int x = (int)lround(star.x), y = (int)lround(star.y);
		if (x < 5 || y < 5 || x >= field.width - 5 || y >= field.height - 5) continue;
		double r, g, b;
		stack->pixel_value(x, y, r, g, b);
		const double ex = x - star.x, ey = y - star.y;
		sum += r - field.background;
		peaks += star.flux * exp(-(ex * ex + ey * ey) / (2 * field.sigma_x * field.sigma_x));
	}
	return peaks > 0 ? sum / peaks : 0;
}

struct Shift {
	double dx, dy, rotation;
};

static preview_image *stacked(LiveStacker &stacker, Field field, const std::vector<Star> &stars, const std::vector<Shift> &shifts, bool align, int *added = nullptr) {
	stacker.startStack();
	int count = 0;
	for (const Shift &shift : shifts) {
		field.dx = shift.dx;
		field.dy = shift.dy;
		field.rotation = shift.rotation;
		std::vector<uint16_t> frame = draw(field, stars);
		preview_image *image = preview_of(field, frame);
		if (stacker.addImage(image, align)) count++;
		delete image;
	}
	if (added) *added = count;
	return stacker.currentStack();
}

static void test_live_stacker() {
	section("live stacking");
	Field field;
	random_state = 21;
	std::vector<Star> stars = star_list(45, field.width, field.height, 25);
	const std::vector<Shift> shifts = { { 0, 0, 0 }, { 6, -4, 0 }, { -9, 7, 0 }, { 3, 11, 0 } };

	LiveStacker stacker;
	check(stacker.alignmentMethod() == LiveStacker::ALIGN_KD_TREE_ROTATION && stacker.interpolationMethod() == LiveStacker::INTERP_BICUBIC, "the stacker fits an affine transform and interpolates bicubic by default");
	check(!stacker.isStarted() && stacker.currentStack() == nullptr, "a new stack has nothing");

	int added = 0;
	preview_image *stack = stacked(stacker, field, stars, shifts, false, &added);
	check(added == 4 && stacker.stackCount() == 4 && stacker.isStarted(), "4 frames are added");
	check(stack && stack->m_pix_format == PIX_FMT_F32 && stack->width() == field.width && stack->height() == field.height, "the stack of 16-bit frames is a float image of their size");
	const double unaligned = stack ? sharpness(stack, stars, field) : 0;
	check(unaligned < 0.4, "without alignment the stars of shifted frames are smeared, %.2f of their peak", unaligned);
	double r, g, b;
	if (stack) stack->pixel_value(10, 10, r, g, b);
	check(stack && near(r, 1000, 15), "the stack is the mean of the frames, the sky is 1000, got %.1f", r);
	delete stack;

	struct {
		const char *name;
		LiveStacker::AlignmentMethod method;
	} methods[] = {
		{ "the affine fit", LiveStacker::ALIGN_KD_TREE_ROTATION },
		{ "the k-d tree", LiveStacker::ALIGN_KD_TREE },
		{ "the centroids", LiveStacker::ALIGN_CENTROIDS },
		{ "the Hough votes", LiveStacker::ALIGN_HOUGH },
	};
	for (auto &method : methods) {
		stacker.setAlignmentMethod(method.method);
		stack = stacked(stacker, field, stars, shifts, true);
		const double aligned = stack ? sharpness(stack, stars, field) : 0;
		check(aligned > 0.85, "%s aligns shifted frames, the stars have %.2f of their peak", method.name, aligned);
		delete stack;
	}

	stacker.setAlignmentMethod(LiveStacker::ALIGN_KD_TREE_ROTATION);
	const std::vector<Shift> rotated = { { 0, 0, 0 }, { 2, -3, 0.6 }, { -4, 2, -0.8 } };
	stack = stacked(stacker, field, stars, rotated, true);
	double aligned = stack ? sharpness(stack, stars, field) : 0;
	check(aligned > 0.8, "the affine fit aligns rotated frames, the stars have %.2f of their peak", aligned);
	delete stack;
	stacker.setAlignmentMethod(LiveStacker::ALIGN_KD_TREE);
	stack = stacked(stacker, field, stars, rotated, true);
	double translated = stack ? sharpness(stack, stars, field) : 0;
	check(translated < aligned, "a shift alone aligns rotated frames less well, %.2f against %.2f", translated, aligned);
	delete stack;

	stacker.setAlignmentMethod(LiveStacker::ALIGN_KD_TREE_ROTATION);
	const std::vector<Shift> half_pixel = { { 0, 0, 0 }, { 3.5, -2.5, 0 } };
	for (auto method : { LiveStacker::INTERP_NEAREST, LiveStacker::INTERP_BILINEAR, LiveStacker::INTERP_BICUBIC }) {
		stacker.setInterpolationMethod(method);
		stack = stacked(stacker, field, stars, half_pixel, true);
		double value = stack ? sharpness(stack, stars, field) : 0;
		check(value > 0.6, "interpolation %d stacks frames shifted by half a pixel, %.2f of the peak", method, value);
		delete stack;
	}
	stacker.setInterpolationMethod(LiveStacker::INTERP_BICUBIC);

	// frames that do not fit
	stack = stacked(stacker, field, stars, { { 0, 0, 0 } }, true);
	delete stack;
	Field other = field;
	other.width = 200;
	std::vector<uint16_t> frame = draw(other, {});
	preview_image *image = preview_of(other, frame);
	check(!stacker.addImage(image), "a frame of another size is refused");
	delete image;
	std::vector<uint8_t> frame8(field.width * field.height, 10);
	image = create_preview(field.width, field.height, PIX_FMT_Y8, (char *)frame8.data(), config());
	check(!stacker.addImage(image), "a frame of another format is refused");
	delete image;
	check(!stacker.addImage(nullptr), "no frame is refused");
	preview_image no_data(10, 10, QImage::Format_RGB32);
	check(!stacker.addImage(&no_data), "a frame without data is refused");
	check(stacker.stackCount() == 1, "the refused frames are not counted");

	// a frame without stars is stacked without alignment
	std::vector<uint16_t> blank(field.width * field.height, 1000);
	image = preview_of(field, blank);
	check(stacker.addImage(image), "a frame without stars is stacked");
	delete image;

	stacker.resetStack();
	check(stacker.stackCount() == 0 && stacker.currentStack() == nullptr, "a reset stack has nothing");

	// colour
	std::vector<uint8_t> rgb(field.width * field.height * 3);
	random_state = 21;
	frame = draw(field, stars);
	for (size_t i = 0; i < frame.size(); i++) {
		rgb[3 * i] = std::min(255, frame[i] / 200);
		rgb[3 * i + 1] = std::min(255, frame[i] / 250);
		rgb[3 * i + 2] = std::min(255, frame[i] / 300);
	}
	for (int i = 0; i < 2; i++) {
		image = create_preview(field.width, field.height, PIX_FMT_RGB24, (char *)rgb.data(), config());
		stacker.addImage(image);
		delete image;
	}
	stack = stacker.currentStack();
	check(stack && stack->m_pix_format == PIX_FMT_RGBF && stacker.stackCount() == 2, "the stack of colour frames is a float colour image");
	if (stack) stack->pixel_value(10, 10, r, g, b);
	check(stack && near(r, 5, 1) && near(g, 4, 1) && near(b, 3.3, 1), "the colour stack keeps the colour of the sky, got %.1f %.1f %.1f", r, g, b);
	delete stack;
}

// ---- preview_image

static void test_preview_image() {
	section("preview image");
	const int w = 400, h = 300;
	std::vector<uint16_t> data(w * h, 100);
	preview_image *image = create_preview(w, h, PIX_FMT_Y16, (char *)data.data(), config());
	double ra = 0, dec = 0;
	check(image && image->wcs_data(10, 10, &ra, &dec) == -1 && image->image_center(&ra, &dec) == -1, "an image without WCS has no coordinates");
	image->set_wcs_data(150, 40, 150.1, 40.1, 30, 0, 1.5 / 3600);
	check(image->wcs_data(10, 10, &ra, &dec) == -1, "a WCS without parity gives no coordinates");
	image->set_wcs_data(150, 40, 150.1, 40.1, 30, 1, 1.5 / 3600);
	check(image->image_center(&ra, &dec) == 0 && ra == 150 && dec == 40, "the centre of the image is the centre of its WCS");
	double x = 0, y = 0;
	double tra = 0, tdec = 0, scale = 0;
	check(image->wcs_data(w / 2.0, h / 2.0, &ra, &dec, &tra, &tdec) == 0 && near(ra, 150, 1e-9) && near(dec, 40, 1e-9), "the middle of the image is at its centre");
	check(tra == 150.1 && tdec == 40.1, "the middle of the image is where the telescope points, got %g, %g", tra, tdec);
	check(image->wcs_data(50, 260, &ra, &dec, &tra, &tdec, &scale) == 0 && scale == 1.5 / 3600, "a pixel has coordinates and the scale");
	check(image->wcs_xy(ra, dec, &x, &y) == 0 && near(x, 50, 0.01) && near(y, 260, 0.01), "the coordinates of the pixel 50, 260 lead back to it, got %.3f, %.3f", x, y);
	check(near(tra - ra, 0.1, 0.02) && near(tdec - dec, 0.1, 0.01), "the telescope coordinates of a pixel are offset as the telescope is, got %g, %g", tra - ra, tdec - dec);
	image->set_wcs_data(150, 40, 150.1, 40.1, 30, -1, 1.5 / 3600);
	check(image->wcs_data(50, 260, &ra, &dec) == 0 && image->wcs_xy(ra, dec, &x, &y) == 0 && near(x, 50, 0.01) && near(y, 260, 0.01), "with the parity -1 the coordinates of the pixel 50, 260 lead back to it, got %.3f, %.3f", x, y);
	check(image->wcs_xy(330, -40, &x, &y) == -1, "the point opposite the centre is not in the image");

	preview_image copy(*image);
	check(copy.m_raw_data == image->m_raw_data && copy.m_pix_scale == image->m_pix_scale && copy.width() == w, "a copy of a preview shares its data and its WCS");
	preview_image assigned;
	assigned = *image;
	check(assigned.m_raw_data == image->m_raw_data && assigned.m_center_ra == 150, "an assigned preview shares its data and its WCS");
	delete image;
	double r = 0, g = 0, b = 0;
	check(copy.pixel_value(5, 5, r, g, b) == PIX_FMT_Y16 && r == 100, "the copy keeps the data after the original is gone");

	preview_image indexed(4, 4, QImage::Format_Indexed8);
	check(indexed.pixel_value(1, 1, r, g, b) == PIX_FMT_INDEX && r == -1, "an indexed image without data has no value");
	preview_image plain(4, 4, QImage::Format_RGB32);
	plain.fill(qRgb(1, 2, 3));
	check(plain.pixel_value(1, 1, r, g, b) == PIX_FMT_RGB24 && r == 1 && g == 2 && b == 3, "an image without data has the value of its colour");
}

int main(int argc, char **argv) {
	if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");
	QApplication app(argc, argv);
	// Ain reads the numbers of the files with the C locale, see main.cpp
	setlocale(LC_NUMERIC, "C");

	test_fits();
	test_xisf();
	test_raw();
	test_debayer();
	test_jpeg_and_qt();
	test_dslr_raw();
	test_stretch();
	test_stats();
	test_snr();
	test_inspector();
	test_inspector_accuracy();
	test_inspector_false_stars();
	test_snr_accuracy();
	test_snr_colour_and_close_stars();
	test_snr_overlay();
	test_inspector_overlay();
	test_live_stacker();
	test_preview_image();

	printf("  image_pipeline_test: %d passed, %d failed\n", passed, failed);
	return failed ? 1 : 0;
}
