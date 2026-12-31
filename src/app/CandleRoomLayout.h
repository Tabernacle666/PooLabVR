#pragma once

namespace OASIS::Social::CandleRoom {
// Inside dimensions in metres. The plank surface and the front edge
// align with the existing walkable pad. The roof pitch is 6 in 12.
constexpr float inch=.0254f,floorY=.16f,front=2.90f,back=6.65f,half=1.9f;
constexpr float length=back-front,middle=(front+back)/2;
constexpr float beam=.15f,tieBottom=2.62f-beam/2,eave=tieBottom+beam,rise=half/2;
constexpr float ties[]={front+beam,middle,back-beam};
constexpr float wallThickness=6*inch;
struct Block {float x,y,z,width,height,depth;};
// The flat inner faces describe the nominal masonry plane, independent
// of individual chipped edges and mortar joints in the rendered stone.
constexpr Block walls[]={
    {-(half+wallThickness/2),(floorY+eave)/2,middle,wallThickness,eave-floorY,length+2*wallThickness},
    {  half+wallThickness/2, (floorY+eave)/2,middle,wallThickness,eave-floorY,length+2*wallThickness},
    {0,(floorY+eave)/2,front-wallThickness/2,2*half,eave-floorY,wallThickness},
    {0,(floorY+eave)/2,back +wallThickness/2,2*half,eave-floorY,wallThickness}
};
}
