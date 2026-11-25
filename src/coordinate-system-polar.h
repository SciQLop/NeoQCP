/***************************************************************************
**                                                                        **
**  NeoQCP                                                                **
**                                                                        **
**  This program is free software: you can redistribute it and/or modify  **
**  it under the terms of the GNU General Public License as published by  **
**  the Free Software Foundation, either version 3 of the License, or     **
**  (at your option) any later version.                                   **
**                                                                        **
****************************************************************************/

#ifndef QCP_COORDINATE_SYSTEM_POLAR_H
#define QCP_COORDINATE_SYSTEM_POLAR_H

#include "coordinate-system.h"

class QCPPolarArea;
class QCPPolarAxisAngular;
class QCPPolarAxisRadial;

/*! \brief The polar system: one angular axis and one radial axis of a polar area.

  It lives in its own header so the cartesian system's header stays free of the polar axes; the
  area creates it, and it maps exactly as the polar axes draw, with the radial fraction clamped to
  the outermost ring.
*/
class QCP_LIB_DECL QCPPolarSystem : public QCPCoordinateSystem
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(QCPPolarSystem)

public:
    [[nodiscard]] QCPTransform transform() const override;
    [[nodiscard]] QRect clipRect() const override;
    [[nodiscard]] QPainterPath clipPath() const override;
    //! The disc is the painter's clip; the GPU scissor stays its bounding square.
    [[nodiscard]] bool clipsToPath() const override { return true; }
    [[nodiscard]] bool contains(QPointF pixel) const override;
    [[nodiscard]] QCPKeyWindow keyWindow() const override;
    [[nodiscard]] QCPTransform::Kind kind() const override { return QCPTransform::Kind::Polar; }
    //! A polar area offers none of the cartesian capabilities: it has no rect, no straight key.
    [[nodiscard]] QCP::Capabilities capabilities() const override;

private:
    friend class QCPPolarArea;
    QCPPolarSystem(QCPPolarArea* area, QCPPolarAxisAngular* angular, QCPPolarAxisRadial* radial);

    [[nodiscard]] QCPPolarArea* polarArea() const;
    [[nodiscard]] QCPPolarAxisAngular* angularAxis() const;
    [[nodiscard]] QCPPolarAxisRadial* radialAxis() const;
};

#endif // QCP_COORDINATE_SYSTEM_POLAR_H
