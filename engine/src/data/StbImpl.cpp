// Implémentation de stb_image (une seule unité de compilation).
#define STB_IMAGE_IMPLEMENTATION
#define STBI_WINDOWS_UTF8  // chemins UTF-8 (dossier Documents avec accents)
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include <stb_image.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBIW_WINDOWS_UTF8
#include <stb_image_write.h>
