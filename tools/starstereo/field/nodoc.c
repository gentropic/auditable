/*
 * NODOC.C -- the field edition has one dataset and no layers: the net draws
 * the dataset itself (net_draw, nlayers 0), so the document's code (core/doc.c,
 * some 4 KB) stays out of a program that must fit in 64.
 */
#include "doc.h"

int nlayers = 0;
void doc_draw_layers(canvas *c) { (void)c; }
