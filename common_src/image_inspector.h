#ifndef IMAGE_INSPECTOR_H
#define IMAGE_INSPECTOR_H

#include <vector>
#include <QPointF>
#include <string>

class preview_image;

// The inspector measures the stars in 9 cells of a grid: the corners, the middles of the edges and
// the centre. Each cell gets the median HFD of its stars, their eccentricity and its direction:
//
//  1. the sky of each cell is a mesh of clipped medians, it is subtracted with the gradients
//  2. single hot pixels are removed and the cell is smoothed
//  3. connected pixels above the noise are an object, so a defocused ring is one star
//  4. saturated, touching, irregular and cut objects are skipped, and hot pixels of a debayered image
//  5. the brightest stars are measured in an aperture of the typical size of the stars of the image
//  6. they must stand out from the light in the same apertures all over the image
//
// The steps run on all cores but one. The result does not depend on the number of threads.

// Final inspection result
struct InspectionResult {
	// 8 directions clockwise from the top: N, NE, E, SE, S, SW, W, NW. A HFD of 0 means no stars.
	std::vector<double> dirs;
	std::vector<double> dirs_error;        // standard errors of the HFD
	double center_hfd = 0.0;
	double center_error = 0.0;
	int center_detected = 0;
	int center_used = 0;
	int center_rejected = 0;

	std::vector<int> detected_dirs;        // size 8
	std::vector<int> used_dirs;            // size 8
	std::vector<int> rejected_dirs;        // size 8

	std::vector<QPointF> used_points;      // scene coords (image pixels)
	std::vector<double> used_radii;        // radii in image pixels
	std::vector<QPointF> rejected_points;  // scene coords

	// size gx*gy, 0 in the cells with less than InspectorConfig::min_stars used stars
	std::vector<double> cell_eccentricity;
	std::vector<double> cell_major_angle;  // degrees, range [0,180)

	std::string error_message;
};

struct InspectorConfig {
	int grid_x = 5;
	int grid_y = 5;
	double snr_threshold = 10.0;             // of the noise of the light in apertures all over the image
	double detection_threshold_sigma = 4.0;  // of the noise of the smoothed image
	double hfd_outlier_threshold = 3.0;      // of the MAD based sigma of the cell
	int min_stars = 4;                       // a cell with less has no eccentricity
	int max_stars = 300;                     // measured in a cell, the brightest
	int threads = 0;                         // 0 - all cores but one
};

class ImageInspector {
public:
	ImageInspector();
	explicit ImageInspector(const InspectorConfig& config);
	~ImageInspector();

	InspectionResult inspect(const preview_image& img) const;
	InspectionResult inspect(const preview_image& img, int gx, int gy, double snr_threshold) const;

	const InspectorConfig& config() const { return m_config; }
	void setConfig(const InspectorConfig& config) { m_config = config; }

private:
	InspectorConfig m_config;
};

#endif // IMAGE_INSPECTOR_H
