#include "image_inspector.h"
#include "imagepreview.h"
#include "star_measure.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>
#include <thread>

namespace {

const int TILE_MARGIN = 64;          // pixels around a cell, for the stars at its border
const int OWNER_MARGIN = 8;          // the centre of a star can move that much when it is refined
const int MESH_SIZE = 64;            // pixels of a mesh cell of the sky
const int BAND_HEIGHT = 64;          // rows processed at once, they fit in the cache
const int KERNEL_RADIUS = 4;
const double KERNEL_SIGMA = 1.5;
const int MIN_AREA = 5;
const double SATURATION_LEVEL = 0.98;    // of the maximum of the image
const double FLAT_TOP = 0.999;           // a flat top is saturated too, at any level
const int FLAT_TOP_PIXELS = 6;
const double HOT_PIXEL_SIGMA = 15.0;
const double HOT_PIXEL_NEIGHBOUR = 0.2;  // the neighbours of the peak of a star are above that
const double ONE_COLOUR = 0.95;          // part of the light of a debayered hot pixel in its colour
const double HOT_PIXEL_SPREAD = 0.1;     // of its peak, a star has more light two pixels away
const float HOT_PIXEL_RADIUS = 7.0f;     // of the smoothed dot, 3x3 pixels and the kernel
const size_t TYPICAL_STARS = 300;
const double APERTURE = 3.5;             // of the typical HFR
const double MIN_APERTURE = 5.0;
const double MAX_APERTURE = 38.0;        // the aperture and its sky ring fit in the margin
const double SKY_RING = 1.6;             // of the aperture
const double MIN_HFR = 0.7;              // smaller than that is not a star
const double MAX_HFR = 0.6;              // of the aperture, a star is concentrated and noise is not
const int NOISE_APERTURES = 8;           // in a row and in a column of a cell
const float BRIGHT_OBJECT = 5.0f;        // of the detection threshold, it is not noise
const double NEIGHBOUR_LEVEL = 0.03;     // fainter neighbours do not disturb the star
const double STAR_RADIUS = 3.0;          // of the HFR, for the marker

// ---- threads

class Workers {
public:
	explicit Workers(int threads) : m_threads(threads) {
		if (m_threads <= 0) m_threads = static_cast<int>(std::thread::hardware_concurrency()) - 1;
		m_threads = std::min(std::max(m_threads, 1), 16);
	}

	// Calls job(i) for each i < count, in no particular order
	template <typename Job>
	void run(int count, int chunk, const Job &job) const {
		std::atomic<int> next(0);
		auto work = [&]() {
			for (;;) {
				const int first = next.fetch_add(chunk);
				if (first >= count) break;
				for (int i = first; i < std::min(count, first + chunk); i++) job(i);
			}
		};
		std::vector<std::thread> threads;
		const int extra = std::min(m_threads, (count + chunk - 1) / chunk) - 1;
		for (int i = 0; i < extra; i++) {
			try {
				threads.emplace_back(work);
			} catch (...) {
				break; // no more threads, the rest do the job
			}
		}
		work();
		for (std::thread &thread : threads) thread.join();
	}

private:
	int m_threads;
};

// ---- data

struct Object {
	float x = 0;
	float y = 0;
	float peak = 0;
	float radius = 0;
	bool irregular = false;  // or cut by the edge
	bool saturated = false;
	bool owned = false;      // in the cell of the tile, not in its margin
};

// A cell with a margin
struct Tile {
	int cell = 0;
	int cell_x0 = 0, cell_y0 = 0, cell_x1 = 0, cell_y1 = 0;
	int x0 = 0, y0 = 0, width = 0, height = 0;
	int mesh_width = 0, mesh_height = 0;
	std::vector<float> sky, sigma;
	std::vector<float> pixels;     // without the sky
	std::vector<float> smoothed;
	std::vector<Object> objects;
};

struct Star {
	int cell = 0;
	double x = 0, y = 0;
	double hfd = 0;
	double e1 = 0, e2 = 0;
	bool valid = false;
	bool used = true;
};

struct TileItem {
	int tile;
	int item;
};

struct Candidate {
	int tile;
	int object;
	float peak;
};

bool brighter(const Candidate &a, const Candidate &b) {
	if (a.peak != b.peak) return a.peak > b.peak;
	return a.tile != b.tile ? a.tile < b.tile : a.object < b.object;
}

float medianOfDoubles(const std::vector<double> &values) {
	std::vector<float> copy(values.begin(), values.end());
	return medianOf(copy);
}

// ---- analysis

template <typename T>
class Analysis {
public:
	Analysis(const T *data, int channels, int width, int height, double gain, const InspectorConfig &config)
		: m_data(data), m_channels(channels), m_width(width), m_height(height), m_gain(gain)
		, m_config(config), m_workers(config.threads) {}

	InspectionResult run() {
		makeTiles();
		findLimits();
		measureSky();
		subtractSky();
		removeHotPixels();
		smooth();
		findObjects();
		std::vector<Star> stars = measureStars();
		return assemble(stars);
	}

private:
	const T *m_data;
	const int m_channels;
	const int m_width;
	const int m_height;
	const double m_gain;
	const InspectorConfig &m_config;
	const Workers m_workers;

	std::vector<Tile> m_tiles;
	std::vector<TileItem> m_bands;
	float m_saturation = 0;
	float m_min_noise = 0;    // the noise can not be below the step of the values
	float m_noise = 0;
	float m_threshold = 0;

	// the value of a pixel, the sum of the colours. Not finite values of float images are 0.
	float value(int x, int y) const {
		const T *p = m_data + (static_cast<size_t>(y) * m_width + x) * m_channels;
		const float v = m_channels == 1 ? static_cast<float>(p[0]) : static_cast<float>(p[0]) + static_cast<float>(p[1]) + static_cast<float>(p[2]);
		return std::numeric_limits<T>::is_integer || std::isfinite(v) ? v : 0.0f;
	}

	void makeTiles() {
		const int gx = m_config.grid_x, gy = m_config.grid_y;
		for (int cy = 0; cy < gy; cy++) {
			if (cy != 0 && cy != gy / 2 && cy != gy - 1) continue;
			for (int cx = 0; cx < gx; cx++) {
				if (cx != 0 && cx != gx / 2 && cx != gx - 1) continue;
				Tile tile;
				tile.cell = cy * gx + cx;
				tile.cell_x0 = static_cast<int>(static_cast<int64_t>(cx) * m_width / gx);
				tile.cell_x1 = static_cast<int>(static_cast<int64_t>(cx + 1) * m_width / gx);
				tile.cell_y0 = static_cast<int>(static_cast<int64_t>(cy) * m_height / gy);
				tile.cell_y1 = static_cast<int>(static_cast<int64_t>(cy + 1) * m_height / gy);
				if (tile.cell_x0 == tile.cell_x1 || tile.cell_y0 == tile.cell_y1) continue;
				tile.x0 = std::max(0, tile.cell_x0 - TILE_MARGIN);
				tile.y0 = std::max(0, tile.cell_y0 - TILE_MARGIN);
				tile.width = std::min(m_width, tile.cell_x1 + TILE_MARGIN) - tile.x0;
				tile.height = std::min(m_height, tile.cell_y1 + TILE_MARGIN) - tile.y0;
				tile.mesh_width = std::max(1, tile.width / MESH_SIZE);
				tile.mesh_height = std::max(1, tile.height / MESH_SIZE);
				tile.sky.resize(tile.mesh_width * tile.mesh_height);
				tile.sigma.resize(tile.sky.size());
				m_tiles.push_back(std::move(tile));
			}
		}
		m_workers.run(static_cast<int>(m_tiles.size()), 1, [&](int i) {
			Tile &tile = m_tiles[i];
			tile.pixels.resize(static_cast<size_t>(tile.width) * tile.height);
			tile.smoothed.resize(tile.pixels.size());
		});
		for (size_t i = 0; i < m_tiles.size(); i++) {
			for (int y = 0; y < m_tiles[i].height; y += BAND_HEIGHT) m_bands.push_back({ static_cast<int>(i), y });
		}
	}

	template <typename Job>
	void forEachRow(const Job &job) const {
		m_workers.run(static_cast<int>(m_bands.size()), 1, [&](int i) {
			const int height = m_tiles[m_bands[i].tile].height;
			for (int y = m_bands[i].item; y < std::min(height, m_bands[i].item + BAND_HEIGHT); y++) job(m_bands[i].tile, y);
		});
	}

	void findLimits() {
		std::vector<float> maximums(m_height, 0);
		m_workers.run(m_height, BAND_HEIGHT, [&](int y) {
			float maximum = 0;
			for (int x = 0; x < m_width; x++) maximum = std::max(maximum, value(x, y));
			maximums[y] = maximum;
		});
		const float maximum = *std::max_element(maximums.begin(), maximums.end());
		m_saturation = static_cast<float>(SATURATION_LEVEL * maximum);
		m_min_noise = std::numeric_limits<T>::is_integer ? 0.3f : std::max(maximum * 3e-6f, 1e-12f);
	}

	void measureSky() {
		std::vector<TileItem> rows;
		for (size_t i = 0; i < m_tiles.size(); i++) {
			for (int j = 0; j < m_tiles[i].mesh_height; j++) rows.push_back({ static_cast<int>(i), j });
		}
		m_workers.run(static_cast<int>(rows.size()), 1, [&](int index) {
			Tile &tile = m_tiles[rows[index].tile];
			const int j = rows[index].item;
			const int top = j * tile.height / tile.mesh_height, bottom = (j + 1) * tile.height / tile.mesh_height;
			std::vector<float> values;
			for (int i = 0; i < tile.mesh_width; i++) {
				const int left = i * tile.width / tile.mesh_width, right = (i + 1) * tile.width / tile.mesh_width;
				values.clear();
				// a quarter of the pixels is enough
				for (int y = top; y < bottom; y += 2) {
					for (int x = left + (y / 2 & 1); x < right; x += 2) values.push_back(value(tile.x0 + x, tile.y0 + y));
				}
				clippedSky(values, tile.sky[j * tile.mesh_width + i], tile.sigma[j * tile.mesh_width + i]);
			}
		});

		std::vector<float> sigmas;
		for (Tile &tile : m_tiles) {
			// a large star or a part of a nebula in one mesh cell does not change the sky
			tile.sky = medianFiltered(tile.sky, tile.mesh_width, tile.mesh_height);
			sigmas.insert(sigmas.end(), tile.sigma.begin(), tile.sigma.end());
		}
		m_noise = std::max(medianOf(sigmas), m_min_noise);
	}

	static std::vector<float> medianFiltered(const std::vector<float> &mesh, int width, int height) {
		std::vector<float> result(mesh.size()), values;
		for (int j = 0; j < height; j++) {
			for (int i = 0; i < width; i++) {
				values.clear();
				for (int y = std::max(0, j - 1); y <= std::min(height - 1, j + 1); y++) {
					for (int x = std::max(0, i - 1); x <= std::min(width - 1, i + 1); x++) values.push_back(mesh[y * width + x]);
				}
				result[j * width + i] = medianOf(values);
			}
		}
		return result;
	}

	void subtractSky() {
		forEachRow([&](int tile_index, int y) {
			Tile &tile = m_tiles[tile_index];
			const int mesh_width = tile.mesh_width;
			// the sky of this row at the centres of the mesh cells, linear between them
			const float mesh_y = std::min(std::max((y + 0.5f) * tile.mesh_height / tile.height - 0.5f, 0.0f), tile.mesh_height - 1.0f);
			const int j0 = static_cast<int>(mesh_y), j1 = std::min(j0 + 1, tile.mesh_height - 1);
			const float part = mesh_y - j0;
			std::vector<float> sky(mesh_width);
			for (int i = 0; i < mesh_width; i++) sky[i] = (1 - part) * tile.sky[j0 * mesh_width + i] + part * tile.sky[j1 * mesh_width + i];

			float *row = &tile.pixels[static_cast<size_t>(y) * tile.width];
			for (int x = 0; x < tile.width; x++) row[x] = value(tile.x0 + x, tile.y0 + y);
			const float step = static_cast<float>(mesh_width) / tile.width;
			int x = 0;
			for (int i = -1; i < mesh_width; i++) {
				const int end = i == mesh_width - 1 ? tile.width : std::min(tile.width, static_cast<int>(std::ceil((i + 1.5f) / step - 0.5f)));
				const float left = sky[std::max(i, 0)], right = sky[std::min(i + 1, mesh_width - 1)];
				const float slope = (right - left) * step;
				const float first = left + ((x + 0.5f) * step - 0.5f - i) * (right - left);
				const int start = x;
				for (; x < end; x++) row[x] -= first + slope * (x - start);
			}
		});
	}

	// A hot pixel looks like a small star once the image is smoothed
	void removeHotPixels() {
		struct Fix { size_t index; float value; };
		std::vector<std::vector<Fix>> fixes(m_bands.size());
		const float limit = static_cast<float>(HOT_PIXEL_SIGMA * m_noise);
		m_workers.run(static_cast<int>(m_bands.size()), 1, [&](int band) {
			const Tile &tile = m_tiles[m_bands[band].tile];
			const int width = tile.width;
			const int last = std::min(tile.height - 1, m_bands[band].item + BAND_HEIGHT);
			std::vector<float> neighbours;
			for (int y = std::max(1, m_bands[band].item); y < last; y++) {
				const float *row = &tile.pixels[static_cast<size_t>(y) * width];
				for (int x = 1; x < width - 1; x++) {
					if (row[x] < limit) continue;
					const float allowed = static_cast<float>(HOT_PIXEL_NEIGHBOUR * row[x] + 2 * m_noise);
					if (row[x - 1] > allowed || row[x + 1] > allowed || row[x - width] > allowed || row[x + width] > allowed) continue;
					neighbours = { row[x - 1], row[x + 1], row[x - width], row[x + width],
						row[x - width - 1], row[x - width + 1], row[x + width - 1], row[x + width + 1] };
					if (*std::max_element(neighbours.begin(), neighbours.end()) > allowed) continue;
					fixes[band].push_back({ static_cast<size_t>(y) * width + x, medianOf(neighbours) });
				}
			}
		});
		for (size_t band = 0; band < fixes.size(); band++) {
			for (const Fix &fix : fixes[band]) m_tiles[m_bands[band].tile].pixels[fix.index] = fix.value;
		}
	}

	void smooth() {
		float kernel[KERNEL_RADIUS + 1];
		float sum = 0;
		for (int i = 0; i <= KERNEL_RADIUS; i++) {
			kernel[i] = static_cast<float>(std::exp(-i * i / (2 * KERNEL_SIGMA * KERNEL_SIGMA)));
			sum += i ? 2 * kernel[i] : kernel[i];
		}
		for (float &k : kernel) k /= sum;
		const float k0 = kernel[0], k1 = kernel[1], k2 = kernel[2], k3 = kernel[3], k4 = kernel[4];

		forEachRow([&](int tile_index, int y) {
			Tile &tile = m_tiles[tile_index];
			const int width = tile.width;
			const float *r[2 * KERNEL_RADIUS + 1];
			for (int i = -KERNEL_RADIUS; i <= KERNEL_RADIUS; i++) {
				r[i + KERNEL_RADIUS] = &tile.pixels[static_cast<size_t>(std::min(std::max(y + i, 0), tile.height - 1)) * width];
			}
			std::vector<float> buffer(width + 2 * KERNEL_RADIUS);
			float *column = &buffer[KERNEL_RADIUS];
			for (int x = 0; x < width; x++) {
				column[x] = k0 * r[4][x] + k1 * (r[3][x] + r[5][x]) + k2 * (r[2][x] + r[6][x]) + k3 * (r[1][x] + r[7][x]) + k4 * (r[0][x] + r[8][x]);
			}
			for (int i = 0; i < KERNEL_RADIUS; i++) {
				buffer[i] = column[0];
				column[width + i] = column[width - 1];
			}
			float *out = &tile.smoothed[static_cast<size_t>(y) * width];
			for (int x = 0; x < width; x++) {
				const float *c = column + x;
				out[x] = k0 * c[0] + k1 * (c[-1] + c[1]) + k2 * (c[-2] + c[2]) + k3 * (c[-3] + c[3]) + k4 * (c[-4] + c[4]);
			}
		});

		// The noise of the smoothed image is measured and not only calculated, because
		// the pixels of a debayered image are not independent.
		float squares = k0 * k0;
		for (int i = 1; i <= KERNEL_RADIUS; i++) squares += 2 * kernel[i] * kernel[i];
		std::vector<float> sample, scratch;
		for (const Tile &tile : m_tiles) {
			for (size_t i = 0; i < tile.smoothed.size(); i += 97) sample.push_back(tile.smoothed[i]);
		}
		const float median = medianOf(sample);
		const float noise = std::max(m_noise * squares, sigmaOf(sample, median, scratch));
		m_threshold = static_cast<float>(m_config.detection_threshold_sigma * noise);
	}

	void findObjects() {
		m_workers.run(static_cast<int>(m_tiles.size()), 1, [&](int tile_index) {
			Tile &tile = m_tiles[tile_index];
			const int width = tile.width, height = tile.height;
			std::vector<float> &image = tile.smoothed;
			std::vector<int> members; // it is the queue too
			for (int start = 0; start < width * height; start++) {
				if (!(image[start] >= m_threshold)) continue;
				Object object;
				double sum = 0, sum_x = 0, sum_y = 0;
				members.clear();
				auto take = [&](int p) {
					if (!(image[p] >= m_threshold)) return;
					sum += image[p];
					sum_x += static_cast<double>(image[p]) * (p % width);
					sum_y += static_cast<double>(image[p]) * (p / width);
					object.peak = std::max(object.peak, image[p]);
					image[p] = -std::numeric_limits<float>::max(); // taken
					members.push_back(p);
				};
				take(start);
				float top = 0;
				int top_index = start;
				for (size_t i = 0; i < members.size(); i++) {
					const int p = members[i], x = p % width, y = p / width;
					if (value(tile.x0 + x, tile.y0 + y) >= m_saturation) object.saturated = true;
					if (tile.pixels[p] > top) {
						top = tile.pixels[p];
						top_index = p;
					}
					if (x < 2 || y < 2 || x > width - 3 || y > height - 3) object.irregular = true;
					if (x > 0) take(p - 1);
					if (x < width - 1) take(p + 1);
					if (y > 0) take(p - width);
					if (y < height - 1) take(p + width);
				}
				if (members.size() < static_cast<size_t>(MIN_AREA)) continue;

				object.x = static_cast<float>(sum_x / sum);
				object.y = static_cast<float>(sum_y / sum);
				object.radius = std::sqrt(static_cast<float>(members.size() / M_PI));
				float farthest = 0;
				int flat = 0;
				for (int p : members) {
					const float dx = p % width - object.x, dy = p / width - object.y;
					farthest = std::max(farthest, dx * dx + dy * dy);
					if (tile.pixels[p] >= FLAT_TOP * top) flat++;
				}
				if (flat >= FLAT_TOP_PIXELS && top > 200 * m_noise) object.saturated = true;
				// several touching stars, a trail or a piece of a nebula
				if (std::sqrt(farthest) > 2.2f * object.radius + 1) object.irregular = true;
				if (m_channels == 3 && object.radius < HOT_PIXEL_RADIUS && isDebayeredHotPixel(tile.x0 + top_index % width, tile.y0 + top_index / width)) object.irregular = true;
				const float x = object.x + tile.x0, y = object.y + tile.y0;
				object.owned = x >= tile.cell_x0 - OWNER_MARGIN && x < tile.cell_x1 + OWNER_MARGIN &&
					y >= tile.cell_y0 - OWNER_MARGIN && y < tile.cell_y1 + OWNER_MARGIN;
				tile.objects.push_back(object);
			}
			std::vector<float>().swap(tile.smoothed);
		});
	}

	// Debayering spreads a hot pixel to its neighbours, in one colour and not farther: a red or a blue one
	// to all 8 and a green one to 4 of them. A star has light in all colours or, if the others are lost,
	// beyond these pixels.
	bool isDebayeredHotPixel(int cx, int cy) const {
		const int distance = 4;
		if (cx < distance || cy < distance || cx >= m_width - distance || cy >= m_height - distance) return false;
		auto at = [&](int dx, int dy, int channel) {
			return static_cast<double>(m_data[(static_cast<size_t>(cy + dy) * m_width + cx + dx) * 3 + channel]);
		};
		double light[3], sky[3], sum = 0;
		for (int channel = 0; channel < 3; channel++) {
			double center = 0;
			std::vector<float> around;
			for (int dy = -distance; dy <= distance; dy++) {
				for (int dx = -distance; dx <= distance; dx++) {
					if (std::abs(dx) <= 1 && std::abs(dy) <= 1) center += at(dx, dy, channel) / 9;
					else if (std::abs(dx) == distance || std::abs(dy) == distance) around.push_back(static_cast<float>(at(dx, dy, channel)));
				}
			}
			sky[channel] = medianOf(around);
			light[channel] = std::max(0.0, center - sky[channel]);
			sum += light[channel];
		}
		const int colour = static_cast<int>(std::max_element(light, light + 3) - light);
		if (!(sum > 0) || light[colour] <= ONE_COLOUR * sum) return false;

		const double limit = sky[colour] + HOT_PIXEL_SPREAD * (at(0, 0, colour) - sky[colour]) + 3 * m_noise;
		for (int dy = -2; dy <= 2; dy++) {
			for (int dx = -2; dx <= 2; dx++) {
				const bool second = std::abs(dx) == 2 || std::abs(dy) == 2;
				const bool corner = colour == 1 && std::abs(dx) == 1 && std::abs(dy) == 1;
				if ((second || corner) && at(dx, dy, colour) > limit) return false;
			}
		}
		return true;
	}

	// The median HFR of the brightest stars, 0 if there are none
	double typicalHFR() const {
		std::vector<Candidate> bright;
		for (size_t t = 0; t < m_tiles.size(); t++) {
			for (size_t i = 0; i < m_tiles[t].objects.size(); i++) {
				const Object &object = m_tiles[t].objects[i];
				if (object.owned && !object.saturated && !object.irregular && object.peak > 2 * m_threshold) {
					bright.push_back({ static_cast<int>(t), static_cast<int>(i), object.peak });
				}
			}
		}
		const size_t count = std::min(bright.size(), TYPICAL_STARS);
		std::partial_sort(bright.begin(), bright.begin() + count, bright.end(), brighter);
		std::vector<double> radii;
		for (size_t i = 0; i < count; i++) {
			const Tile &tile = m_tiles[bright[i].tile];
			const Object &object = tile.objects[bright[i].object];
			double hfr, flux;
			const double aperture = std::min(MAX_APERTURE, std::max(MIN_APERTURE + 1, object.radius * 1.3));
			if (halfFluxRadius(patchOf(tile), object.x, object.y, aperture, 0, hfr, flux)) radii.push_back(hfr);
		}
		return medianOfDoubles(radii);
	}

	static StarPatch patchOf(const Tile &tile) {
		return { tile.pixels.data(), tile.width, tile.height };
	}

	static bool hasNeighbour(const Tile &tile, const std::vector<std::vector<int>> &bins, int bins_x, int bins_y, int bin_size, int index, double aperture) {
		const Object &object = tile.objects[index];
		const int column = static_cast<int>(object.x) / bin_size, row = static_cast<int>(object.y) / bin_size;
		const int reach = static_cast<int>(aperture + TILE_MARGIN) / bin_size + 1;
		for (int y = std::max(0, row - reach); y <= std::min(bins_y - 1, row + reach); y++) {
			for (int x = std::max(0, column - reach); x <= std::min(bins_x - 1, column + reach); x++) {
				for (int i : bins[y * bins_x + x]) {
					const Object &other = tile.objects[i];
					if (i == index || other.peak <= NEIGHBOUR_LEVEL * object.peak) continue;
					const double dx = other.x - object.x, dy = other.y - object.y, distance = aperture + other.radius;
					if (dx * dx + dy * dy < distance * distance) return true;
				}
			}
		}
		return false;
	}

	// The mean of the sky in a ring around the aperture and its noise
	static bool skyAround(const StarPatch &patch, double x, double y, double aperture, double &sky, float &sigma) {
		const double outer = aperture * SKY_RING;
		std::vector<float> ring;
		for (int j = std::max(0, static_cast<int>(std::ceil(y - outer))); j <= std::min(patch.height - 1, static_cast<int>(y + outer)); j++) {
			for (int i = std::max(0, static_cast<int>(std::ceil(x - outer))); i <= std::min(patch.width - 1, static_cast<int>(x + outer)); i++) {
				const double r2 = (i - x) * (i - x) + (j - y) * (j - y);
				if (r2 > aperture * aperture && r2 <= outer * outer) ring.push_back(patch.at(i, j));
			}
		}
		if (ring.empty()) return false;
		float median;
		clippedSky(ring, median, sigma);
		sky = median;
		if (!ring.empty()) {
			sky = 0;
			for (float value : ring) sky += value;
			sky /= ring.size();
		}
		return true;
	}

	// The light in apertures all over the image, as the stars are measured. It shows the real noise of the
	// flux: the pixels of a debayered image are not independent, and a few brighter pixels in an
	// otherwise even sky look like a signal. The places at bright objects are left out. Fainter stars make
	// some apertures brighter and not darker, so only the dark half is used.
	void measureFluxNoise(double aperture, double &offset, double &noise) const {
		const int per_cell = NOISE_APERTURES * NOISE_APERTURES;
		std::vector<float> fluxes(m_tiles.size() * per_cell, std::numeric_limits<float>::quiet_NaN());
		m_workers.run(static_cast<int>(fluxes.size()), 16, [&](int index) {
			const Tile &tile = m_tiles[index / per_cell];
			const int column = index % NOISE_APERTURES, row = index % per_cell / NOISE_APERTURES;
			const double x = tile.cell_x0 - tile.x0 + (column + 0.5) * (tile.cell_x1 - tile.cell_x0) / NOISE_APERTURES;
			const double y = tile.cell_y0 - tile.y0 + (row + 0.5) * (tile.cell_y1 - tile.cell_y0) / NOISE_APERTURES;
			for (const Object &object : tile.objects) {
				if (object.peak > BRIGHT_OBJECT * m_threshold && std::hypot(object.x - x, object.y - y) < SKY_RING * aperture + object.radius) return;
			}
			double sky, flux;
			float sigma;
			if (apertureFlux(patchOf(tile), x, y, aperture, flux) && skyAround(patchOf(tile), x, y, aperture, sky, sigma)) {
				fluxes[index] = static_cast<float>(flux - sky * M_PI * aperture * aperture);
			}
		});
		fluxes.erase(std::remove_if(fluxes.begin(), fluxes.end(), [](float flux) { return !std::isfinite(flux); }), fluxes.end());
		offset = noise = 0;
		if (fluxes.size() < static_cast<size_t>(NOISE_APERTURES)) return;
		std::sort(fluxes.begin(), fluxes.end());
		const double median = fluxes[fluxes.size() / 2];
		offset = std::max(0.0, median);
		noise = median - fluxes[static_cast<size_t>(fluxes.size() * 0.1587)];
	}

	std::vector<Star> measureStars() const {
		std::vector<Star> stars;
		const double typical = typicalHFR();
		if (typical <= 0) return stars;
		const double aperture = std::min(MAX_APERTURE, std::max(MIN_APERTURE, APERTURE * typical));

		double offset, noise;
		measureFluxNoise(aperture, offset, noise);

		// the brightest isolated stars of each cell
		std::vector<std::vector<Candidate>> chosen(m_tiles.size());
		m_workers.run(static_cast<int>(m_tiles.size()), 1, [&](int t) {
			const Tile &tile = m_tiles[t];
			const int bin_size = 32;
			const int bins_x = tile.width / bin_size + 1, bins_y = tile.height / bin_size + 1;
			std::vector<std::vector<int>> bins(static_cast<size_t>(bins_x) * bins_y);
			for (size_t i = 0; i < tile.objects.size(); i++) {
				bins[static_cast<int>(tile.objects[i].y) / bin_size * bins_x + static_cast<int>(tile.objects[i].x) / bin_size].push_back(static_cast<int>(i));
			}
			for (size_t i = 0; i < tile.objects.size(); i++) {
				const Object &object = tile.objects[i];
				if (!object.owned || object.saturated || object.irregular) continue;
				if (hasNeighbour(tile, bins, bins_x, bins_y, bin_size, static_cast<int>(i), aperture)) continue;
				chosen[t].push_back({ t, static_cast<int>(i), object.peak });
			}
			std::sort(chosen[t].begin(), chosen[t].end(), brighter);
			if (chosen[t].size() > static_cast<size_t>(m_config.max_stars)) chosen[t].resize(m_config.max_stars);
		});

		std::vector<Candidate> candidates;
		for (const auto &list : chosen) candidates.insert(candidates.end(), list.begin(), list.end());
		stars.resize(candidates.size());
		m_workers.run(static_cast<int>(candidates.size()), 16, [&](int i) {
			const Tile &tile = m_tiles[candidates[i].tile];
			stars[i] = measure(tile, tile.objects[candidates[i].object], typical, aperture, offset, noise);
		});
		stars.erase(std::remove_if(stars.begin(), stars.end(), [](const Star &star) { return !star.valid; }), stars.end());
		return stars;
	}

	Star measure(const Tile &tile, const Object &object, double typical, double aperture, double flux_offset, double flux_noise) const {
		Star star;
		const StarPatch patch = patchOf(tile);
		double x = object.x, y = object.y;
		StarShape shape;
		if (!starShape(patch, x, y, typical, aperture, shape)) return star;

		// a star in the margin belongs to the next cell
		const double image_x = x + tile.x0, image_y = y + tile.y0;
		if (image_x < tile.cell_x0 || image_x >= tile.cell_x1 || image_y < tile.cell_y0 || image_y >= tile.cell_y1) return star;

		// what is left of the sky around the star
		double sky;
		float sigma;
		if (!skyAround(patch, x, y, aperture, sky, sigma)) return star;

		double hfr, flux;
		if (!halfFluxRadius(patch, x, y, aperture, sky, hfr, flux) || hfr < MIN_HFR || hfr > MAX_HFR * aperture) return star;
		const double noise = std::max(flux_noise, std::max(sigma, m_min_noise) * std::sqrt(M_PI) * aperture) * m_gain;
		const double electrons = (flux - flux_offset) * m_gain;
		if (electrons <= 0) return star;
		const double snr = electrons / std::sqrt(electrons + noise * noise);
		if (!(snr >= m_config.snr_threshold)) return star;

		star.cell = tile.cell;
		star.x = image_x + 0.5;
		star.y = image_y + 0.5;
		star.hfd = 2 * hfr;
		star.e1 = shape.e1();
		star.e2 = shape.e2();
		star.valid = true;
		return star;
	}

	InspectionResult assemble(std::vector<Star> &stars) const {
		const int gx = m_config.grid_x, gy = m_config.grid_y;
		InspectionResult result;
		result.dirs.assign(8, 0.0);
		result.dirs_error.assign(8, 0.0);
		result.detected_dirs.assign(8, 0);
		result.used_dirs.assign(8, 0);
		result.rejected_dirs.assign(8, 0);
		result.cell_eccentricity.assign(gx * gy, 0.0);
		result.cell_major_angle.assign(gx * gy, 0.0);

		bool enough = false;
		int total = 0, cells = 0;
		for (const Tile &tile : m_tiles) {
			std::vector<Star*> cell;
			for (Star &star : stars) {
				if (star.cell == tile.cell) cell.push_back(&star);
			}
			double hfd = 0, error = 0;
			int used = 0;
			for (int iteration = 0; iteration < 4; iteration++) {
				std::vector<float> values, scratch;
				for (const Star *star : cell) {
					if (star->used) values.push_back(static_cast<float>(star->hfd));
				}
				used = static_cast<int>(values.size());
				if (values.empty()) break;
				hfd = medianOf(values);
				const double sigma = sigmaOf(values, static_cast<float>(hfd), scratch);
				error = 1.2533 * sigma / std::sqrt(static_cast<double>(used)); // of a median
				const double limit = m_config.hfd_outlier_threshold * std::max(sigma, 0.01 * hfd);
				bool changed = false;
				for (Star *star : cell) {
					if (star->used && std::fabs(star->hfd - hfd) > limit) {
						star->used = false;
						changed = true;
					}
				}
				if (!changed) break;
			}
			// the last pass could reject some after they were counted
			used = static_cast<int>(std::count_if(cell.begin(), cell.end(), [](const Star *star) { return star->used; }));

			total += used;
			if (used > 0) cells++;
			if (used >= m_config.min_stars) {
				enough = true;
				std::vector<double> e1, e2;
				for (const Star *star : cell) {
					if (!star->used) continue;
					e1.push_back(star->e1);
					e2.push_back(star->e2);
				}
				const double median_e1 = medianOfDoubles(e1), median_e2 = medianOfDoubles(e2);
				result.cell_eccentricity[tile.cell] = eccentricityOf(median_e1, median_e2);
				result.cell_major_angle[tile.cell] = majorAxisAngleOf(median_e1, median_e2);
			}

			const int detected = static_cast<int>(cell.size());
			const int direction = directionOf(tile.cell % gx, tile.cell / gx);
			if (direction < 0) {
				result.center_hfd = hfd;
				result.center_error = error;
				result.center_detected = detected;
				result.center_used = used;
				result.center_rejected = detected - used;
			} else {
				result.dirs[direction] = hfd;
				result.dirs_error[direction] = error;
				result.detected_dirs[direction] = detected;
				result.used_dirs[direction] = used;
				result.rejected_dirs[direction] = detected - used;
			}
			for (const Star *star : cell) {
				if (star->used) {
					result.used_points.emplace_back(star->x, star->y);
					result.used_radii.push_back(star->hfd / 2 * STAR_RADIUS);
				} else {
					result.rejected_points.emplace_back(star->x, star->y);
				}
			}
		}

		// a few stars in most of the cells are a result too
		if (!enough && (total < 2 * m_config.min_stars || cells < 5)) {
			InspectionResult failed;
			failed.error_message = "Not enough usable stars detected";
			return failed;
		}
		return result;
	}

	// 0 - 7 clockwise from the top, -1 for the centre
	int directionOf(int cx, int cy) const {
		static const int directions[3][3] = { { 7, 0, 1 }, { 6, -1, 2 }, { 5, 4, 3 } };
		const int column = cx == m_config.grid_x / 2 ? 1 : (cx == 0 ? 0 : 2);
		const int row = cy == m_config.grid_y / 2 ? 1 : (cy == 0 ? 0 : 2);
		return directions[row][column];
	}
};

template <typename T>
InspectionResult analyze(const preview_image &img, int channels, double gain, const InspectorConfig &config) {
	return Analysis<T>(reinterpret_cast<const T*>(img.m_raw_data), channels, img.width(), img.height(), gain, config).run();
}

} // anonymous namespace

ImageInspector::ImageInspector() = default;

ImageInspector::ImageInspector(const InspectorConfig& config)
	: m_config(config)
{}

ImageInspector::~ImageInspector() = default;

InspectionResult ImageInspector::inspect(const preview_image& img) const {
	InspectionResult result;
	if (img.m_raw_data == nullptr) {
		result.error_message = "Image has no raw data";
		return result;
	}
	if (img.width() <= 0 || img.height() <= 0) {
		result.error_message = "Invalid image dimensions";
		return result;
	}

	InspectorConfig config = m_config;
	config.grid_x = std::max(1, config.grid_x);
	config.grid_y = std::max(1, config.grid_y);

	// the gain is electrons per unit, as in the SNR calculator: 1 for integer and 65535 for normalized images
	switch (img.m_pix_format) {
		case PIX_FMT_Y8:    return analyze<uint8_t>(img, 1, 1.0, config);
		case PIX_FMT_Y16:   return analyze<uint16_t>(img, 1, 1.0, config);
		case PIX_FMT_Y32:   return analyze<uint32_t>(img, 1, 1.0, config);
		case PIX_FMT_F32:   return analyze<float>(img, 1, 65535.0, config);
		case PIX_FMT_RGB24: return analyze<uint8_t>(img, 3, 1.0, config);
		case PIX_FMT_RGB48: return analyze<uint16_t>(img, 3, 1.0, config);
		case PIX_FMT_RGB96: return analyze<uint32_t>(img, 3, 1.0, config);
		case PIX_FMT_RGBF:  return analyze<float>(img, 3, 65535.0, config);
		default:
			result.error_message = "Unsupported pixel format";
			return result;
	}
}

InspectionResult ImageInspector::inspect(const preview_image& img, int gx, int gy, double snr_threshold) const {
	InspectorConfig config = m_config;
	config.grid_x = gx;
	config.grid_y = gy;
	config.snr_threshold = snr_threshold;
	return ImageInspector(config).inspect(img);
}
