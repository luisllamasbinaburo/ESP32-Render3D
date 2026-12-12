#pragma once
// Set to 0 for the procedural knot instead of the bundled spacecraft.
#define CORE_S3_USE_STL 1

#if CORE_S3_USE_STL
#include "Model.h"
#include "Small.h"
#include "Lite.h"

const render3d::Mesh models[]={SampleMesh,SmallMesh,LiteMesh};
bool initModels() { return true; }
#else
#include "Knot.h"
#endif
