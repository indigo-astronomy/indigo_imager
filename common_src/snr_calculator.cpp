#include "snr_calculator.h"
#include "star_measure.h"
#include <cmath>
#include <vector>
#include <algorithm>
#include <limits>
#include "indigo/indigo_bus.h"

// SNR Calculation Constants
namespace {

const int STAR_SEARCH_RADIUS = 4;              // around the click
const double STAR_DETECTION_SIGMA = 5.0;       // of the mean of 3x3 pixels at the peak

// The star is measured in a patch of the image. The aperture and the sky ring follow its size.
const int PATCH_RADIUS = 80;
const double INITIAL_APERTURE = 8.0;
const double MIN_APERTURE = 5.0;
const double MAX_APERTURE = 50.0;
const double APERTURE_MULTIPLIER = 3.5;        // of the HFR
const double MIN_SKY_RADIUS = 15.0;
const double SKY_RADIUS_MULTIPLIER = 1.2;      // of the aperture
const double SKY_RING_WIDTH = 12.0;
const int MAX_ITERATIONS = 10;
const double HFR_MIN_VALID = 0.6;              // a hot pixel is smaller
const double HFR_MAX_VALID = 20.0;

// Star aperture
const double STAR_APERTURE_MULTIPLIER = 3.5;   // HFR multiplier for star aperture
const double STAR_APERTURE_MAX_RADIUS = 25.0;

// Background annulus
const double BG_INNER_RADIUS_MULTIPLIER = 2.0; // star_radius multiplier
const double BG_OUTER_RADIUS_MULTIPLIER = 3.0; // star_radius multiplier
const double BG_MAX_RADIUS = 50.0;
const double BG_MIN_WIDTH = 5.0;
const double BG_SIGMA_CLIP_THRESHOLD = 3.0;
const double BG_MAD_SCALE_FACTOR = 1.4826;

// Saturation detection
const int SATURATION_CHECK_RADIUS = 5;         // Radius to check for flat peak
const double SATURATION_FLATNESS_THRESHOLD = 0.001;  // Max variation for flat peak, of the height of the star
const int SATURATION_MIN_FLAT_PIXELS = 6;      // Min number of pixels at peak for saturation

// The noise of a debayered image. Its pixels are not independent, a sum of them is noisier than it seems
const int NOISE_BLOCK = 8;
const int NOISE_BLOCK_STEP = 4;
const double NOISE_RING_WIDTH = 24.0;
const size_t MIN_NOISE_BLOCKS = 20;
const double MAX_NOISE_CORRELATION = 2.5;      // of a bilinear interpolation, more is a nebula or faint stars

// Another star in the aperture
const double CLOSE_STAR_MIN_DISTANCE = 2.5;
const double CLOSE_STAR_RADIUS = 1.25;         // of the aperture, a star at its edge has light in it
const double CLOSE_STAR_SMOOTHING = 0.4;       // of the HFR, a large star needs more against the noise
const double CLOSE_STAR_MIN_HEIGHT = 0.1;      // of the height of the star
const double CLOSE_STAR_SIGMA = 5.0;           // above the sky and above the light between the stars
const double CLOSE_STAR_MAX_DIP = 0.85;        // the light between the stars, of the height of the fainter one
const double CLOSE_STAR_MAX_RING = 0.7;        // the light around at the same distance, a defocused star is a ring
const double HOT_PIXEL_PART = 0.5;             // of the light around it

// A float image is normalized to 1 if the star is not brighter than that, otherwise it is in ADU
const double NORMALIZED_MAX = 1.5;
const double NORMALIZED_GAIN = 65535.0;        // 1.0 = 65535 electrons

// The pixels of an image. A pixel of a colour image is the mean of its colours. The colours of a
// debayered image are interpolated, the sum would count its light three times.
template <typename T>
struct Pixels {
	const T *data;
	int width;
	int height;
	int channels;

	double channel(int x, int y, int c) const {
		return static_cast<double>(data[(static_cast<size_t>(y) * width + x) * channels + c]);
	}
	double at(int x, int y) const {
		if (channels == 1) return channel(x, y, 0);
		return (channel(x, y, 0) + channel(x, y, 1) + channel(x, y, 2)) / 3;
	}
};

// A part of the image around the star. Out of the image it has the value of the nearest pixel.
struct Patch {
	std::vector<float> pixels;
	int size;
	int x0;
	int y0;

	StarPatch star() const { return { pixels.data(), size, size }; }
};

template <typename T>
Patch cutPatch(const Pixels<T> &image, int cx, int cy) {
	Patch patch;
	patch.size = 2 * PATCH_RADIUS + 1;
	patch.x0 = cx - PATCH_RADIUS;
	patch.y0 = cy - PATCH_RADIUS;
	patch.pixels.resize(static_cast<size_t>(patch.size) * patch.size);
	for (int y = 0; y < patch.size; y++) {
		const int row = std::min(std::max(patch.y0 + y, 0), image.height - 1);
		for (int x = 0; x < patch.size; x++) {
			const int column = std::min(std::max(patch.x0 + x, 0), image.width - 1);
			patch.pixels[static_cast<size_t>(y) * patch.size + x] = static_cast<float>(image.at(column, row));
		}
	}
	return patch;
}

// The sky in a ring around the star. Only the pixels of the image are used.
bool skyInRing(const Patch &patch, int width, int height, double x, double y, double inner, double outer, float &sky, float &sigma) {
	std::vector<float> values;
	const int top = std::max(0, static_cast<int>(y - outer)), bottom = std::min(patch.size - 1, static_cast<int>(y + outer) + 1);
	const int left = std::max(0, static_cast<int>(x - outer)), right = std::min(patch.size - 1, static_cast<int>(x + outer) + 1);
	for (int j = top; j <= bottom; j++) {
		if (patch.y0 + j < 0 || patch.y0 + j >= height) continue;
		for (int i = left; i <= right; i++) {
			if (patch.x0 + i < 0 || patch.x0 + i >= width) continue;
			const double r = std::hypot(i - x, j - y);
			if (r >= inner && r <= outer) values.push_back(patch.star().at(i, j));
		}
	}
	if (values.empty()) return false;
	clippedSky(values, sky, sigma);
	return true;
}

// The noise of a sum of pixels to the noise of independent pixels, measured with blocks in the ring.
// It is 1 for a monochrome image.
double noiseCorrelation(const Patch &patch, int width, int height, double x, double y, double inner, double outer, double sigma) {
	std::vector<float> sums;
	for (int j = 0; j + NOISE_BLOCK <= patch.size; j += NOISE_BLOCK_STEP) {
		if (patch.y0 + j < 0 || patch.y0 + j + NOISE_BLOCK > height) continue;
		for (int i = 0; i + NOISE_BLOCK <= patch.size; i += NOISE_BLOCK_STEP) {
			if (patch.x0 + i < 0 || patch.x0 + i + NOISE_BLOCK > width) continue;
			const double r = std::hypot(i + NOISE_BLOCK / 2.0 - x, j + NOISE_BLOCK / 2.0 - y);
			if (r < inner || r > outer) continue;
			double sum = 0;
			for (int v = 0; v < NOISE_BLOCK; v++) {
				for (int u = 0; u < NOISE_BLOCK; u++) sum += patch.star().at(i + u, j + v);
			}
			sums.push_back(static_cast<float>(sum));
		}
	}
	if (sums.size() < MIN_NOISE_BLOCKS || sigma <= 0) return 1;
	float middle = 0, block_sigma = 0;
	clippedSky(sums, middle, block_sigma);
	return std::min(MAX_NOISE_CORRELATION, std::max(1.0, block_sigma / (NOISE_BLOCK * sigma)));
}

// Is there another star in the aperture? It has its own peak, with less light between the two.
bool hasCloseStar(const Patch &patch, double x, double y, double star_radius, double hfr, double sky, double sigma, double correlation, double gain) {
	const double radius = CLOSE_STAR_RADIUS * star_radius;
	const int box = std::max(1, static_cast<int>(CLOSE_STAR_SMOOTHING * hfr + 0.5));
	const int box_pixels = (2 * box + 1) * (2 * box + 1);
	const int reach = static_cast<int>(std::ceil(radius)) + 2;
	const int cx = static_cast<int>(x + 0.5), cy = static_cast<int>(y + 0.5);
	const int size = 2 * reach + 1;
	if (cx - reach < box || cy - reach < box || cx + reach + box >= patch.size || cy + reach + box >= patch.size) return false;

	// the mean of the pixels around above the sky
	std::vector<double> smooth(static_cast<size_t>(size) * size);
	for (int j = 0; j < size; j++) {
		for (int i = 0; i < size; i++) {
			double sum = 0;
			for (int v = -box; v <= box; v++) {
				for (int u = -box; u <= box; u++) sum += patch.star().at(cx - reach + i + u, cy - reach + j + v) - sky;
			}
			smooth[static_cast<size_t>(j) * size + i] = sum / box_pixels;
		}
	}
	auto light = [&](double px, double py) {
		const int i = std::min(std::max(static_cast<int>(px + 0.5), 0), size - 1), j = std::min(std::max(static_cast<int>(py + 0.5), 0), size - 1);
		return smooth[static_cast<size_t>(j) * size + i];
	};
	x -= cx - reach;
	y -= cy - reach;

	struct Peak { int x; int y; double height; };
	std::vector<Peak> peaks;
	Peak top = { 0, 0, 0 };
	for (int j = 1; j < size - 1; j++) {
		for (int i = 1; i < size - 1; i++) {
			if (std::hypot(i - x, j - y) > radius) continue;
			const double height = smooth[static_cast<size_t>(j) * size + i];
			bool highest = height > 0;
			for (int v = -1; v <= 1 && highest; v++) {
				for (int u = -1; u <= 1; u++) highest = highest && smooth[static_cast<size_t>(j + v) * size + i + u] <= height;
			}
			if (!highest) continue;
			float pixel = 0;
			for (int v = -box; v <= box; v++) {
				for (int u = -box; u <= box; u++) pixel = std::max(pixel, patch.star().at(cx - reach + i + u, cy - reach + j + v));
			}
			if (pixel - sky > HOT_PIXEL_PART * box_pixels * height) continue;
			peaks.push_back({ i, j, height });
			if (height > top.height) top = { i, j, height };
		}
	}

	for (const Peak &peak : peaks) {
		const double distance = std::hypot(peak.x - top.x, peak.y - top.y);
		if (distance < CLOSE_STAR_MIN_DISTANCE || peak.height < CLOSE_STAR_MIN_HEIGHT * top.height) continue;
		const double noise = correlation * std::sqrt((sigma * sigma + peak.height / gain) / box_pixels);
		if (peak.height < CLOSE_STAR_SIGMA * noise) continue;
		double dip = peak.height;
		for (double step = 1; step < distance; step++) {
			dip = std::min(dip, light(peak.x + (top.x - peak.x) * step / distance, peak.y + (top.y - peak.y) * step / distance));
		}
		if (dip > CLOSE_STAR_MAX_DIP * peak.height || peak.height - dip < CLOSE_STAR_SIGMA * noise) continue;
		std::vector<float> ring;
		const double ring_radius = std::hypot(peak.x - x, peak.y - y);
		for (int k = 0; k < 24; k++) {
			ring.push_back(static_cast<float>(light(x + ring_radius * std::cos(k * M_PI / 12), y + ring_radius * std::sin(k * M_PI / 12))));
		}
		if (medianOf(ring) < CLOSE_STAR_MAX_RING * peak.height) return true;
	}
	return false;
}

// Count the pixels within a small radius that are at or very close to the peak value of the channel
template <typename T>
bool isFlatTop(const Pixels<T> &image, int channel, int peak_x, int peak_y, double peak_value, double sky) {
	int flat_pixel_count = 0;
	double threshold = peak_value - (peak_value - sky) * SATURATION_FLATNESS_THRESHOLD;

	for (int dy = -SATURATION_CHECK_RADIUS; dy <= SATURATION_CHECK_RADIUS; dy++) {
		for (int dx = -SATURATION_CHECK_RADIUS; dx <= SATURATION_CHECK_RADIUS; dx++) {
			int px = peak_x + dx;
			int py = peak_y + dy;
			if (px >= 0 && px < image.width && py >= 0 && py < image.height) {
				if (image.channel(px, py, channel) >= threshold) {
					flat_pixel_count++;
				}
			}
		}
	}

	// If we have many pixels at the same (or very similar) peak value, the star is likely saturated
	if (flat_pixel_count >= SATURATION_MIN_FLAT_PIXELS) {
		indigo_debug("SNR: Star appears saturated - %d pixels at peak value %.1f", flat_pixel_count, peak_value);
		return true;
	}
	return false;
}

// One saturated colour is enough. A colour with little light is not checked.
template <typename T>
bool checkSaturation(const Pixels<T> &image, int center_x, int center_y, int search, double sky_radius) {
	struct Top { int x; int y; double value; double sky; };
	std::vector<Top> tops;
	double highest = 0;
	for (int c = 0; c < image.channels; c++) {
		Top top = { center_x, center_y, -1, 0 };
		std::vector<float> ring;
		const int reach = static_cast<int>(sky_radius) + 3;
		for (int y = std::max(0, center_y - reach); y <= std::min(image.height - 1, center_y + reach); y++) {
			for (int x = std::max(0, center_x - reach); x <= std::min(image.width - 1, center_x + reach); x++) {
				const double value = image.channel(x, y, c);
				if (std::hypot(x - center_x, y - center_y) >= sky_radius) ring.push_back(static_cast<float>(value));
				if (std::abs(x - center_x) <= search && std::abs(y - center_y) <= search && value > top.value) top = { x, y, value, 0 };
			}
		}
		top.sky = medianOf(ring);
		highest = std::max(highest, top.value - top.sky);
		tops.push_back(top);
	}
	for (int c = 0; c < image.channels; c++) {
		const Top &top = tops[c];
		if (top.value > top.sky && top.value - top.sky >= highest / 2 && isFlatTop(image, c, top.x, top.y, top.value, top.sky)) return true;
	}
	return false;
}

template <typename T>
bool calculateSignalStatistics(
	const Pixels<T> &image,
	double centroid_x,
	double centroid_y,
	double star_radius,
	double gain,
	SNRResult& result
) {
	const int width = image.width, height = image.height;
	std::vector<double> signal_pixels;
	int aperture_left = std::max(0, static_cast<int>(centroid_x - star_radius - 1));
	int aperture_right = std::min(width - 1, static_cast<int>(centroid_x + star_radius + 1));
	int aperture_top = std::max(0, static_cast<int>(centroid_y - star_radius - 1));
	int aperture_bottom = std::min(height - 1, static_cast<int>(centroid_y + star_radius + 1));

	for (int y = aperture_top; y <= aperture_bottom; y++) {
		for (int x = aperture_left; x <= aperture_right; x++) {
			double dist = std::sqrt(
				(x - centroid_x) * (x - centroid_x) +
				(y - centroid_y) * (y - centroid_y)
			);
			if (dist <= star_radius) {
				signal_pixels.push_back(image.at(x, y));
			}
		}
	}

	if (signal_pixels.empty()) {
		return false;
	}

	double signal_sum = 0;
	for (double val : signal_pixels) {
		signal_sum += val;
	}
	double raw_signal_mean = signal_sum / signal_pixels.size();

	// Calculate net signal mean (background-subtracted)
	result.signal_mean = raw_signal_mean - result.background_mean;

	// For the signal error, use Poisson statistics based on total signal
	// The noise in the net signal comes from:
	// 1. Photon noise from star+background: sqrt(raw_signal_mean), of the electrons
	// 2. Uncertainty in background subtraction: background_stddev
	double photon_noise = std::sqrt(std::max(0.0, raw_signal_mean) / gain);
	double bg_noise = result.background_stddev;
	result.signal_stddev = std::sqrt(photon_noise * photon_noise + bg_noise * bg_noise);
	result.star_pixels = signal_pixels.size();

	return true;
}

template <typename T>
bool calculateBackgroundStatistics(
	const Pixels<T> &image,
	double centroid_x,
	double centroid_y,
	double star_radius,
	double max_radius,
	SNRResult& result
) {
	const int width = image.width, height = image.height;
	double inner_radius = star_radius * BG_INNER_RADIUS_MULTIPLIER;
	double outer_radius = star_radius * BG_OUTER_RADIUS_MULTIPLIER;
	// a large star still has a ring
	outer_radius = std::max(std::min(outer_radius, max_radius), inner_radius + BG_MIN_WIDTH);

	// Store annulus radii in result
	result.background_inner_radius = inner_radius;
	result.background_outer_radius = outer_radius;

	std::vector<double> bg_annulus_pixels;
	int bg_left = std::max(0, static_cast<int>(centroid_x - outer_radius - 1));
	int bg_right = std::min(width - 1, static_cast<int>(centroid_x + outer_radius + 1));
	int bg_top = std::max(0, static_cast<int>(centroid_y - outer_radius - 1));
	int bg_bottom = std::min(height - 1, static_cast<int>(centroid_y + outer_radius + 1));

	for (int y = bg_top; y <= bg_bottom; y++) {
		for (int x = bg_left; x <= bg_right; x++) {
			double dist = std::sqrt(
				(x - centroid_x) * (x - centroid_x) +
				(y - centroid_y) * (y - centroid_y)
			);
			if (dist >= inner_radius && dist <= outer_radius) {
				bg_annulus_pixels.push_back(image.at(x, y));
			}
		}
	}

	if (bg_annulus_pixels.empty()) {
		return false;
	}

	std::sort(bg_annulus_pixels.begin(), bg_annulus_pixels.end());

	// Calculate median and MAD for robustness
	double bg_median = bg_annulus_pixels[bg_annulus_pixels.size() / 2];

	std::vector<double> deviations;
	for (double val : bg_annulus_pixels) {
		deviations.push_back(std::abs(val - bg_median));
	}
	std::sort(deviations.begin(), deviations.end());
	double mad = deviations[deviations.size() / 2];
	double bg_stddev_robust = BG_MAD_SCALE_FACTOR * mad;

	// Sigma-clip: remove outliers beyond 3σ
	std::vector<double> clipped_bg;
	for (double val : bg_annulus_pixels) {
		if (std::abs(val - bg_median) < BG_SIGMA_CLIP_THRESHOLD * bg_stddev_robust) {
			clipped_bg.push_back(val);
		}
	}

	if (clipped_bg.empty()) {
		clipped_bg = bg_annulus_pixels;
	}

	double bg_sum = 0;
	for (double val : clipped_bg) {
		bg_sum += val;
	}
	result.background_mean = bg_sum / clipped_bg.size();

	double bg_var = 0;
	for (double val : clipped_bg) {
		double diff = val - result.background_mean;
		bg_var += diff * diff;
	}
	result.background_stddev = std::sqrt(bg_var / clipped_bg.size());
	result.background_pixels = clipped_bg.size();

	return true;
}

void computeFinalSNR(SNRResult& result, double centroid_x, double centroid_y, double star_radius, double gain, double correlation) {
	// the background is already subtracted from the signal mean
	double net_signal = result.signal_mean * result.star_pixels;

	result.total_flux = net_signal;

	// SNR calculation using Poisson noise model:
	// For integer data: gain = e-/ADU (typically 1.0 if unknown)
	// For normalized floats: gain = e-/normalized_unit (65535 means 1.0 = 65535 e-)
	// electrons = pixel_value * gain
	// Poisson noise in electrons = sqrt(electrons)
	// noise² = signal_electrons + n_pixels × bg_variance_electrons

	double background_variance = result.background_stddev * result.background_stddev * correlation * correlation;

	// Convert to electrons using gain, apply Poisson noise, then compute SNR
	double net_signal_electrons = net_signal * gain;
	double bg_variance_electrons = background_variance * gain * gain;
	double noise_squared = std::max(0.0, net_signal_electrons) + result.star_pixels * bg_variance_electrons;

	if (noise_squared > 0) {
		result.snr = net_signal_electrons / std::sqrt(noise_squared);
	} else {
		result.snr = 0;
	}

	result.star_radius = star_radius;
	// the centre of the pixel x is at x + 0.5 in the image
	result.star_x = centroid_x + 0.5;
	result.star_y = centroid_y + 0.5;
	result.valid = (result.snr > 0 && result.snr < 100000);

	indigo_debug("SNR: Final - net_signal=%.1f, noise=%.1f, SNR=%.2f, gain=%.1f",
			net_signal, std::sqrt(std::max(noise_squared, 0.0)), result.snr, gain);
}

template <typename T>
SNRResult calculateSNRTemplate(
	const Pixels<T> &pixels_of_image,
	double click_x,
	double click_y
) {
	const int width = pixels_of_image.width, height = pixels_of_image.height;
	SNRResult result;
	const int cx = static_cast<int>(click_x), cy = static_cast<int>(click_y);
	if (!pixels_of_image.data || cx < 0 || cy < 0 || cx >= width || cy >= height) {
		return result;
	}

	// Step 1: Find the peak near the click, of the mean of 3x3 pixels, so that it is not a noisy pixel
	const Patch patch = cutPatch(pixels_of_image, cx, cy);
	const StarPatch image = patch.star();
	double peak = 0;
	int peak_x = -1, peak_y = -1;
	for (int dy = -STAR_SEARCH_RADIUS; dy <= STAR_SEARCH_RADIUS; dy++) {
		for (int dx = -STAR_SEARCH_RADIUS; dx <= STAR_SEARCH_RADIUS; dx++) {
			if (cx + dx < 0 || cy + dy < 0 || cx + dx >= width || cy + dy >= height) continue;
			const int px = PATCH_RADIUS + dx, py = PATCH_RADIUS + dy;
			double mean = 0;
			for (int j = -1; j <= 1; j++) {
				for (int i = -1; i <= 1; i++) mean += image.at(px + i, py + j) / 9.0;
			}
			if (peak_x < 0 || mean > peak) {
				peak = mean;
				peak_x = px;
				peak_y = py;
			}
		}
	}

	// Step 2: Is it a star? The sky is measured away from it, not under it.
	double x = peak_x, y = peak_y;
	float sky = 0, sigma = 0;
	if (!skyInRing(patch, width, height, x, y, MIN_SKY_RADIUS, MIN_SKY_RADIUS + SKY_RING_WIDTH, sky, sigma)) {
		return result;
	}
	if (!(peak > sky) || peak < sky + STAR_DETECTION_SIGMA * sigma / 3) {
		indigo_debug("SNR: No star detected at (%d,%d) - peak=%.1f, sky=%.1f, sigma=%.1f", cx, cy, peak, sky, sigma);
		return result;
	}

	// Step 3: The HFR in an aperture that follows it. A larger star needs a larger aperture and
	// its sky is farther.
	double aperture = INITIAL_APERTURE, hfr = 0, flux = 0;
	for (int iteration = 0; iteration < MAX_ITERATIONS; iteration++) {
		// the centroid of the light above the noise
		double sum = 0, sum_x = 0, sum_y = 0;
		const double centroid_radius = std::min(aperture, std::max(INITIAL_APERTURE, 2 * hfr));
		for (int j = static_cast<int>(y - centroid_radius); j <= y + centroid_radius; j++) {
			for (int i = static_cast<int>(x - centroid_radius); i <= x + centroid_radius; i++) {
				if (i < 0 || j < 0 || i >= patch.size || j >= patch.size || std::hypot(i - x, j - y) > centroid_radius) continue;
				const double value = image.at(i, j) - sky;
				if (value <= 2 * sigma) continue;
				sum += value;
				sum_x += value * i;
				sum_y += value * j;
			}
		}
		if (sum > 0) {
			x = sum_x / sum;
			y = sum_y / sum;
		}
		if (!halfFluxRadius(image, x, y, aperture, sky, hfr, flux)) {
			indigo_debug("SNR: No flux found in iteration %d", iteration);
			return result;
		}
		const double next = std::min(MAX_APERTURE, std::max(MIN_APERTURE, APERTURE_MULTIPLIER * hfr));
		indigo_debug("SNR: Iteration %d: aperture=%.1f px, HFR=%.2f, flux=%.1f", iteration, aperture, hfr, flux);
		const bool converged = std::fabs(next - aperture) < 0.25;
		aperture = next;
		if (converged && iteration > 0) break;
		const double inner = std::max(MIN_SKY_RADIUS, SKY_RADIUS_MULTIPLIER * aperture);
		if (!skyInRing(patch, width, height, x, y, inner, inner + SKY_RING_WIDTH, sky, sigma)) {
			return result;
		}
	}
	if (hfr < HFR_MIN_VALID || hfr > HFR_MAX_VALID) {
		indigo_debug("SNR: HFR out of range: %.2f", hfr);
		return result;
	}

	// Step 4: The centre and the shape of the star
	StarShape shape;
	std::vector<float> pixels(patch.pixels);
	for (float &pixel : pixels) pixel -= sky;
	double shape_x = x, shape_y = y;
	if (starShape({ pixels.data(), patch.size, patch.size }, shape_x, shape_y, hfr, aperture, shape)) {
		x = shape_x;
		y = shape_y;
		result.eccentricity = eccentricityOf(shape.e1(), shape.e2());
		result.major_axis_angle = majorAxisAngleOf(shape.e1(), shape.e2());
		result.moment_m20 = shape.m20;
		result.moment_m02 = shape.m02;
		result.moment_m11 = shape.m11;
		halfFluxRadius(image, x, y, aperture, sky, hfr, flux);
	}
	result.hfd = hfr * 2.0;
	x += patch.x0;
	y += patch.y0;

	// Step 5: The peak pixel and the saturation
	const int search = std::max(STAR_SEARCH_RADIUS, static_cast<int>(hfr * 1.5));
	const int center_x = static_cast<int>(x + 0.5), center_y = static_cast<int>(y + 0.5);
	result.peak_value = 0;
	for (int py = std::max(0, center_y - search); py <= std::min(height - 1, center_y + search); py++) {
		for (int px = std::max(0, center_x - search); px <= std::min(width - 1, center_x + search); px++) {
			result.peak_value = std::max(result.peak_value, pixels_of_image.at(px, py));
		}
	}
	result.is_saturated = checkSaturation(pixels_of_image, center_x, center_y, search, std::max(MIN_SKY_RADIUS, aperture));
	// 1 electron per ADU, it is not known
	const double gain = !std::numeric_limits<T>::is_integer && result.peak_value < NORMALIZED_MAX ? NORMALIZED_GAIN : 1.0;

	// Step 6: Background and signal statistics
	double star_radius = std::min(std::max(hfr * STAR_APERTURE_MULTIPLIER, 2.0), STAR_APERTURE_MAX_RADIUS);
	if (!calculateBackgroundStatistics(pixels_of_image, x, y, star_radius, BG_MAX_RADIUS, result)) {
		return result;
	}
	if (!calculateSignalStatistics(pixels_of_image, x, y, star_radius, gain, result)) {
		return result;
	}

	// Step 7: Compute final SNR
	const double patch_x = x - patch.x0, patch_y = y - patch.y0;
	double correlation = 1;
	if (pixels_of_image.channels > 1) {
		const double inner = std::max(MIN_SKY_RADIUS, star_radius * BG_INNER_RADIUS_MULTIPLIER);
		correlation = noiseCorrelation(patch, width, height, patch_x, patch_y, inner, inner + NOISE_RING_WIDTH, result.background_stddev);
	}
	computeFinalSNR(result, x, y, star_radius, gain, correlation);
	result.has_close_star = hasCloseStar(patch, patch_x, patch_y, star_radius, hfr, result.background_mean, result.background_stddev, correlation, gain);

	return result;
}

} // anonymous namespace

SNRResult calculateSNR(
	const uint8_t *image_data,
	int width,
	int height,
	int pix_fmt,
	double click_x,
	double click_y
) {
	switch (pix_fmt) {
		case PIX_FMT_Y8:
			return calculateSNRTemplate(Pixels<uint8_t>{ image_data, width, height, 1 }, click_x, click_y);
		case PIX_FMT_Y16:
			return calculateSNRTemplate(Pixels<uint16_t>{ reinterpret_cast<const uint16_t*>(image_data), width, height, 1 }, click_x, click_y);
		case PIX_FMT_Y32:
			return calculateSNRTemplate(Pixels<uint32_t>{ reinterpret_cast<const uint32_t*>(image_data), width, height, 1 }, click_x, click_y);
		case PIX_FMT_F32:
			return calculateSNRTemplate(Pixels<float>{ reinterpret_cast<const float*>(image_data), width, height, 1 }, click_x, click_y);
		case PIX_FMT_RGB24:
			return calculateSNRTemplate(Pixels<uint8_t>{ image_data, width, height, 3 }, click_x, click_y);
		case PIX_FMT_RGB48:
			return calculateSNRTemplate(Pixels<uint16_t>{ reinterpret_cast<const uint16_t*>(image_data), width, height, 3 }, click_x, click_y);
		case PIX_FMT_RGB96:
			return calculateSNRTemplate(Pixels<uint32_t>{ reinterpret_cast<const uint32_t*>(image_data), width, height, 3 }, click_x, click_y);
		case PIX_FMT_RGBF:
			return calculateSNRTemplate(Pixels<float>{ reinterpret_cast<const float*>(image_data), width, height, 3 }, click_x, click_y);
		default: {
			SNRResult result;
			result.error_message = "SNR: Unsupported pixel format";
			return result;
		}
	}
}