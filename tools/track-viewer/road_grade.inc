// Fit a plane to nearby samples of the actual driving surface. A plane fit
// reproduces a constant grade even at a verge, where the sample footprint
// is asymmetric. Sampling in XZ avoids jumps at route-segment boundaries.
static float fittedRoadHeight(const RageRuntimeMesh &mesh, Point p) {
  constexpr double metre = unitsPerMetre;
  double sw = 0, sx = 0, sz = 0, sy = 0, sxx = 0, sxz = 0, szz = 0, sxy = 0,
         szy = 0;
  constexpr double spacing = 3.0, radius = 15.0;
  int cellX = int(std::floor(p[0] / (metre * spacing)));
  int cellZ = int(std::floor(p[2] / (metre * spacing)));
  for (int j = cellZ - 4; j <= cellZ + 5; ++j) {
    for (int i = cellX - 4; i <= cellX + 5; ++i) {
      double x = i * spacing - p[0] / metre, z = j * spacing - p[2] / metre;
      double support = 1.0 - (x * x + z * z) / (radius * radius);
      if (support <= 0)
        continue;
      RageRoadContact hit;
      if (!RuntimeMeshRoadContact(&mesh, i * spacing * metre,
                                  j * spacing * metre, p[1], &hit))
        continue;
      double y = (hit.height - p[1]) / metre;
      if (std::abs(y) > 0.75 * std::hypot(x, z) + 0.5)
        continue;
      const double w = support * support * support * support;
      sw += w;
      sx += w * x;
      sz += w * z;
      sy += w * y;
      sxx += w * x * x;
      sxz += w * x * z;
      szz += w * z * z;
      sxy += w * x * y;
      szy += w * z * y;
    }
  }
  if (sw < 1)
    return p[1];
  sxx -= sx * sx / sw;
  sxz -= sx * sz / sw;
  szz -= sz * sz / sw;
  sxy -= sx * sy / sw;
  szy -= sz * sy / sw;
  const double det = sxx * szz - sxz * sxz;
  if (det < 1e-6)
    return p[1];
  const double gx = (sxy * szz - szy * sxz) / det,
               gz = (szy * sxx - sxy * sxz) / det;
  return float(p[1] + metre * (sy - gx * sx - gz * sz) / sw);
}
