#include "star_measure.h"
#include <algorithm>
#include <cmath>

namespace {

const double MAD_TO_SIGMA = 1.4826;
const double HFR_TO_SIGMA = 1 / 1.17741;
const int RINGS_PER_PIXEL = 4;
const int SHAPE_ITERATIONS = 5;
const size_t COARSE_PART = 10;  // a tenth of the pixels with the same value, sigma below 4 steps

} // anonymous namespace

float medianOf(std::vector<float> &values) {
	if (values.empty()) return 0;
	const size_t middle = values.size() / 2;
	std::nth_element(values.begin(), values.begin() + middle, values.end());
	return values[middle];
}

float sigmaOf(const std::vector<float> &values, float median, std::vector<float> &buffer) {
	buffer.resize(values.size());
	for (size_t i = 0; i < values.size(); i++) buffer[i] = std::fabs(values[i] - median);
	return static_cast<float>(MAD_TO_SIGMA * medianOf(buffer));
}

void clippedSky(std::vector<float> &values, float &sky, float &sigma) {
	std::vector<float> buffer;
	sky = sigma = 0;
	if (values.empty()) return;
	sky = medianOf(values);

	// With a noise of a few steps of the values the MAD is a whole number of steps, and it is 0 if more
	// than a half of the pixels are the same. The mean and the standard deviation are right then.
	const float middle_value = sky;
	const size_t same = std::count(values.begin(), values.end(), middle_value);
	const bool coarse = same * COARSE_PART > values.size();

	for (int i = 0; i < (coarse ? 8 : 3); i++) {
		if (coarse) {
			double sum = 0, squares = 0;
			for (float value : values) sum += value;
			const double mean = sum / values.size();
			for (float value : values) squares += (value - mean) * (value - mean);
			sky = static_cast<float>(mean);
			sigma = static_cast<float>(std::sqrt(squares / values.size()));
		} else {
			sky = medianOf(values);
			sigma = sigmaOf(values, sky, buffer);
		}
		const float middle = sky, limit = 3 * sigma;
		const size_t count = values.size();
		values.erase(std::remove_if(values.begin(), values.end(), [middle, limit](float value) {
			return std::fabs(value - middle) > limit;
		}), values.end());
		if (values.size() == count || values.empty()) break;
	}
}

bool halfFluxRadius(const StarPatch &patch, double x, double y, double aperture, double sky, double &hfr, double &flux) {
	const int x0 = static_cast<int>(std::floor(x - aperture - 1)), x1 = static_cast<int>(std::ceil(x + aperture + 1));
	const int y0 = static_cast<int>(std::floor(y - aperture - 1)), y1 = static_cast<int>(std::ceil(y + aperture + 1));
	if (x0 < 0 || y0 < 0 || x1 >= patch.width || y1 >= patch.height) return false;

	// the flux in rings of a quarter of a pixel
	std::vector<double> rings(static_cast<size_t>(std::ceil(aperture * RINGS_PER_PIXEL)) + 1, 0.0);
	const float radius2 = static_cast<float>(aperture * aperture);
	const float inner2 = static_cast<float>((aperture - 1) * (aperture - 1)), outer2 = static_cast<float>((aperture + 1) * (aperture + 1));
	for (int j = y0; j <= y1; j++) {
		const float dy = static_cast<float>(j - y);
		for (int i = x0; i <= x1; i++) {
			const float dx = static_cast<float>(i - x);
			const float r2 = dx * dx + dy * dy;
			float value = static_cast<float>(patch.at(i, j) - sky);
			if (r2 > 64 && r2 < inner2) {
				rings[static_cast<size_t>(std::sqrt(r2) * RINGS_PER_PIXEL)] += value;
				continue;
			}
			if (r2 > outer2) continue;
			// near the centre and at the edge of the aperture a pixel is split in 9 parts
			value /= 9;
			for (int v = -1; v <= 1; v++) {
				for (int u = -1; u <= 1; u++) {
					const float px = dx + u / 3.0f, py = dy + v / 3.0f;
					const float p2 = px * px + py * py;
					if (p2 < radius2) rings[static_cast<size_t>(std::sqrt(p2) * RINGS_PER_PIXEL)] += value;
				}
			}
		}
	}

	flux = 0;
	for (double ring : rings) flux += ring;
	if (!(flux > 0)) return false;

	double sum = 0;
	for (size_t i = 0; i < rings.size(); i++) {
		if (sum + rings[i] >= flux / 2) {
			hfr = (i + (flux / 2 - sum) / rings[i]) / RINGS_PER_PIXEL;
			return hfr > 0;
		}
		sum += rings[i];
	}
	return false;
}

bool apertureFlux(const StarPatch &patch, double x, double y, double aperture, double &flux) {
	const int x0 = static_cast<int>(std::floor(x - aperture)), x1 = static_cast<int>(std::ceil(x + aperture));
	const int y0 = static_cast<int>(std::floor(y - aperture)), y1 = static_cast<int>(std::ceil(y + aperture));
	if (x0 < 0 || y0 < 0 || x1 >= patch.width || y1 >= patch.height) return false;
	double sum = 0;
	int count = 0;
	for (int j = y0; j <= y1; j++) {
		for (int i = x0; i <= x1; i++) {
			if ((i - x) * (i - x) + (j - y) * (j - y) > aperture * aperture) continue;
			sum += patch.at(i, j);
			count++;
		}
	}
	flux = sum / count * M_PI * aperture * aperture;
	return true;
}

bool starShape(const StarPatch &patch, double &x, double &y, double hfr, double aperture, StarShape &shape) {
	const double start_x = x, start_y = y;
	const double sigma = std::max(1.0, hfr * HFR_TO_SIGMA);
	const double window = sigma * sigma;
	const int radius = static_cast<int>(std::ceil(aperture));
	const int size = 2 * radius + 1;
	const float radius2 = static_cast<float>(aperture * aperture);
	std::vector<float> weight_x(size);
	double m20 = 0, m02 = 0, m11 = 0;

	for (int iteration = 0; iteration < SHAPE_ITERATIONS; iteration++) {
		const int left = static_cast<int>(std::floor(x)) - radius, top = static_cast<int>(std::floor(y)) - radius;
		if (left < 0 || top < 0 || left + size > patch.width || top + size > patch.height) return false;
		for (int i = 0; i < size; i++) {
			const double dx = left + i - x;
			weight_x[i] = static_cast<float>(std::exp(-dx * dx / (2 * window)));
		}
		double sum = 0, sum_x = 0, sum_y = 0;
		m20 = m02 = m11 = 0;
		for (int j = 0; j < size; j++) {
			const float dy = static_cast<float>(top + j - y);
			const float weight_y = static_cast<float>(std::exp(-dy * dy / (2 * window)));
			const float *row = patch.data + static_cast<size_t>(top + j) * patch.width + left;
			float row_0 = 0, row_1 = 0, row_2 = 0;
			for (int i = 0; i < size; i++) {
				const float dx = static_cast<float>(left + i - x);
				if (dx * dx + dy * dy > radius2) continue;
				const float value = row[i] * weight_x[i];
				row_0 += value;
				row_1 += value * dx;
				row_2 += value * dx * dx;
			}
			sum += row_0 * weight_y;
			sum_x += row_1 * weight_y;
			sum_y += row_0 * weight_y * dy;
			m20 += row_2 * weight_y;
			m11 += row_1 * weight_y * dy;
			m02 += row_0 * weight_y * dy * dy;
		}
		if (!(sum > 0)) return false;
		m20 /= sum;
		m02 /= sum;
		m11 /= sum;
		if (iteration < SHAPE_ITERATIONS - 1) {
			// the window halves the shift of a Gaussian star of its size
			x += 2 * sum_x / sum;
			y += 2 * sum_y / sum;
			if (!(std::hypot(x - start_x, y - start_y) <= hfr + 2)) return false;
		}
	}

	// the inverse of the measured matrix is the sum of those of the star and of the window
	const double det = m20 * m02 - m11 * m11;
	if (!(m20 > 0) || !(m02 > 0) || !(det > 0)) return false;
	const double i20 = m02 / det - 1 / window, i02 = m20 / det - 1 / window, i11 = -m11 / det;
	const double inverse_det = i20 * i02 - i11 * i11;
	if (!(inverse_det > 0) || !(i20 > 0)) return false;
	shape.m20 = i02 / inverse_det;
	shape.m02 = i20 / inverse_det;
	shape.m11 = -i11 / inverse_det;
	return true;
}

double eccentricityOf(double e1, double e2) {
	const double e = std::min(0.999, std::hypot(e1, e2));
	// (1 - e) / (1 + e) is the square of the ratio of the axes
	return std::sqrt(1 - (1 - e) / (1 + e));
}

double majorAxisAngleOf(double e1, double e2) {
	double angle = 0.5 * std::atan2(e2, -e1) * 180.0 / M_PI;
	if (angle < 0) angle += 180.0;
	if (angle >= 180.0) angle -= 180.0;
	return angle;
}
