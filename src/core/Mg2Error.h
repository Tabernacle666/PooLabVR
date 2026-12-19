#ifndef OASIS_MG2_ERROR
#define OASIS_MG2_ERROR
// Identical projected-error decision for procedural source traversal and
// resident GPU pages. The CPU keeps planet-space distances in double.
#ifdef __cplusplus
namespace OASIS {
inline bool Mg2Refine(double error,double depth,double focal,double pixels){
#else
bool Mg2Refine(float error,float depth,float focal,float pixels){
#endif
    return error>pixels*depth/focal;
}
#ifdef __cplusplus
}
#endif
#endif
