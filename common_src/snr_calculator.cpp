#include "snr_calculator.h"
#include "star_measure.h"
#include <cmath>
#include <vector>
#include <algorithm>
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

// A part of the image around the star. Out of the image it has the value of the nearest pixel.
struct Patch {
	std::vector<float> pixels;
	int size;
	int x0;
	int y0;

	StarPatch star() const { return { pixels.data(), size, size }; }
};

template <typename T>
Patch cutPatch(const T* data, int width, int height, int cx, int cy) {
	Patch patch;
	patch.size = 2 * PATCH_RADIUS + 1;
	patch.x0 = cx - PATCH_RADIUS;
	patch.y0 = cy - PATCH_RADIUS;
	patch.pixels.resize(static_cast<size_t>(patch.size) * patch.size);
	for (int y = 0; y < patch.size; y++) {
		const int row = std::min(std::max(patch.y0 + y, 0), height - 1);
		for (int x = 0; x < patch.size; x++) {
			const int column = std::min(std::max(patch.x0 + x, 0), width - 1);
			patch.pixels[static_cast<size_t>(y) * patch.size + x] = static_cast<float>(data[static_cast<size_t>(row) * width + column]);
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

template <typename T>
double getPixelValue(const T* data, int x, int y, int width) {
	return static_cast<double>(data[static_cast<size_t>(y) * width + x]);
}

template <typename T>
bool checkSaturation(const T* data, int width, int height, int peak_x, int peak_y, double peak_value, double sky) {
	if (peak_value <= sky) {
		return false;
	}

	// Count pixels within a small radius that are at or very close to the peak value
	int flat_pixel_count = 0;
	double threshold = peak_value - (peak_value - sky) * SATURATION_FLATNESS_THRESHOLD;

	for (int dy = -SATURATION_CHECK_RADIUS; dy <= SATURATION_CHECK_RADIUS; dy++) {
		for (int dx = -SATURATION_CHECK_RADIUS; dx <= SATURATION_CHECK_RADIUS; dx++) {
			int px = peak_x + dx;
			int py = peak_y + dy;
			if (px >= 0 && px < width && py >= 0 && py < height) {
				double val = getPixelValue(data, px, py, width);
				if (val >= threshold) {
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


template <typename T>
bool calculateSignalStatistics(
	const T* data,
	int width,
	int height,
	double centroid_x,
	double centroid_y,
	double star_radius,
	SNRResult& result
) {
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
				signal_pixels.push_back(getPixelValue(data, x, y, width));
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
	// 1. Photon noise from star+background: sqrt(raw_signal_mean)
	// 2. Uncertainty in background subtraction: background_stddev
	double photon_noise = std::sqrt(std::max(0.0, raw_signal_mean));
	double bg_noise = result.background_stddev;
	result.signal_stddev = std::sqrt(photon_noise * photon_noise + bg_noise * bg_noise);
	result.star_pixels = signal_pixels.size();

	return true;
}

template <typename T>
bool calculateBackgroundStatistics(
	const T* data,
	int width,
	int height,
	double centroid_x,
	double centroid_y,
	double star_radius,
	double max_radius,
	SNRResult& result
) {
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
				bg_annulus_pixels.push_back(getPixelValue(data, x, y, width));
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

void computeFinalSNR(SNRResult& result, double centroid_x, double centroid_y, double star_radius, double gain) {
	// the background is already subtracted from the signal mean
	double net_signal = result.signal_mean * result.star_pixels;

	result.total_flux = net_signal;

	// SNR calculation using Poisson noise model:
	// For integer data: gain = e-/ADU (typically 1.0 if unknown)
	// For normalized floats: gain = e-/normalized_unit (65535 means 1.0 = 65535 e-)
	// electrons = pixel_value * gain
	// Poisson noise in electrons = sqrt(electrons)
	// noise² = signal_electrons + n_pixels × bg_variance_electrons

	double background_variance = result.background_stddev * result.background_stddev;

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
	const T *data,
	int width,
	int height,
	double click_x,
	double click_y,
	double gain
) {
	SNRResult result;
	const int cx = static_cast<int>(click_x), cy = static_cast<int>(click_y);
	if (!data || cx < 0 || cy < 0 || cx >= width || cy >= height) {
		return result;
	}

	// Step 1: Find the peak near the click, of the mean of 3x3 pixels, so that it is not a noisy pixel
	const Patch patch = cutPatch(data, width, height, cx, cy);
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
	int top_x = static_cast<int>(x + 0.5), top_y = static_cast<int>(y + 0.5);
	const int search = std::max(STAR_SEARCH_RADIUS, static_cast<int>(hfr * 1.5));
	const int center_x = top_x, center_y = top_y;
	result.peak_value = 0;
	for (int py = std::max(0, center_y - search); py <= std::min(height - 1, center_y + search); py++) {
		for (int px = std::max(0, center_x - search); px <= std::min(width - 1, center_x + search); px++) {
			const double value = getPixelValue(data, px, py, width);
			if (value > result.peak_value) {
				result.peak_value = value;
				top_x = px;
				top_y = py;
			}
		}
	}
	result.is_saturated = checkSaturation(data, width, height, top_x, top_y, result.peak_value, sky);

	// Step 6: Background and signal statistics
	double star_radius = std::min(std::max(hfr * STAR_APERTURE_MULTIPLIER, 2.0), STAR_APERTURE_MAX_RADIUS);
	if (!calculateBackgroundStatistics(data, width, height, x, y, star_radius, BG_MAX_RADIUS, result)) {
		return result;
	}
	if (!calculateSignalStatistics(data, width, height, x, y, star_radius, result)) {
		return result;
	}

	// Step 7: Compute final SNR
	computeFinalSNR(result, x, y, star_radius, gain);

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
			return calculateSNRTemplate(
				reinterpret_cast<const uint8_t*>(image_data),
				width, height, click_x, click_y, 1.0  // gain = 1 e-/ADU
			);
		case PIX_FMT_Y16:
			return calculateSNRTemplate(
				reinterpret_cast<const uint16_t*>(image_data),
				width, height, click_x, click_y, 1.0  // gain = 1 e-/ADU
			);
		case PIX_FMT_Y32:
			return calculateSNRTemplate(
				reinterpret_cast<const uint32_t*>(image_data),
				width, height, click_x, click_y, 1.0  // gain = 1 e-/ADU
			);
		case PIX_FMT_F32:
			return calculateSNRTemplate(
				reinterpret_cast<const float*>(image_data),
				width, height, click_x, click_y, 65535.0  // normalized: 1.0 = 65535 electrons
			);
		default: {
			SNRResult result;
			result.error_message = "SNR: Unsupported pixel format";
			return result;
		}
	}
}