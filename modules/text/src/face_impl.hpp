#pragma once

#include <pure/text/face.hpp>

#include <ft2build.h>
#include FT_FREETYPE_H

#include <hb.h>

#include <memory>
#include <string>
#include <vector>

namespace pure::text
{
struct face::impl
{
    impl()                       = default;
    impl(impl const&)            = delete;
    impl& operator=(impl const&) = delete;
    ~impl();

    // Keeps the FreeType library alive for as long as any face exists,
    // whatever order static caches are destroyed in. Declared first so it is
    // released last.
    std::shared_ptr<FT_LibraryRec_> library;

    std::string                family;
    std::vector<unsigned char> data; // font file; FreeType and HarfBuzz read it in place
    FT_Face                    ft       = nullptr;
    hb_blob_t*                 hb_blob  = nullptr;
    hb_face_t*                 hb_face  = nullptr;
    hb_font_t*                 hb_font  = nullptr; // scale = units per em
    unsigned                   upem     = 1000;
    float                      ascent   = 0.0f; // font units
    float                      descent  = 0.0f; // font units, positive
    float                      line_gap = 0.0f; // font units
};

// The process' FreeType library (null if FreeType failed to initialize).
std::shared_ptr<FT_LibraryRec_> ft_library();

// Loads (or returns the cached) face of a font file. nullptr if it can't be read.
std::shared_ptr<face> load_face(std::string const& path, int index);
} // namespace pure::text
