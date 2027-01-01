#ifndef STAR_MEASURE_H
#define STAR_MEASURE_H

#include <cstddef>
#include <vector>

// Measurement of a single star, shared by the image inspector and the SNR calculator.
// All functions work on a patch of an image with the sky already subtracted. The
// coordinates are pixel indexes: the centre of the pixel x is at x, not at x + 0.5.

struct StarPatch {
	const float *data;
	int width;
	int height;

	float at(int x, int y) const { return data[static_cast<size_t>(y) * width + x]; }
};

struct StarShape {
	// second moments of the star, the blur of the measuring window is removed
	double m20 = 0;
	double m02 = 0;
	double m11 = 0;

	// (a^2 - b^2) / (a^2 + b^2) of the axes as a vector. These can be averaged over
	// many stars: the noise cancels, unlike in the eccentricity, which is never negative.
	double e1() const { return (m20 - m02) / (m20 + m02); }
	double e2() const { return 2 * m11 / (m20 + m02); }
};

// Median and MAD based sigma. Both functions reorder or overwrite the vectors given.
float medianOf(std::vector<float> &values);
float sigmaOf(const std::vector<float> &values, float median, std::vector<float> &buffer);

// The sky and its noise in a sample with the stars clipped off, they are removed from the values
void clippedSky(std::vector<float> &values, float &sky, float &sigma);

// The radius with half of the flux in the aperture. The noise is not clipped at zero, so it does
// not add flux. Returns false if the aperture is not in the patch or there is no flux.
bool halfFluxRadius(const StarPatch &patch, double x, double y, double aperture, double sky, double &hfr, double &flux);

// The sum of the pixels in the aperture. Returns false if it is not in the patch.
bool apertureFlux(const StarPatch &patch, double x, double y, double aperture, double &flux);

// Moves x, y to the centre of the star and measures its shape, both with a Gaussian window
// of the size of a star with this HFR. Returns false if there is no star.
bool starShape(const StarPatch &patch, double &x, double &y, double hfr, double aperture, StarShape &shape);

// From the e1 and e2 above
double eccentricityOf(double e1, double e2);
// Degrees in [0, 180) from the Y axis towards the X axis, the overlays draw it rotated by 90 - angle
double majorAxisAngleOf(double e1, double e2);

#endif // STAR_MEASURE_H
