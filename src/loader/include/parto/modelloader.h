#pragma once

#include <parto/image.h>
#include <parto/loader_export.h>
#include <parto/material.h>
#include <parto/mesh.h>
#include <parto/object.h>
#include <parto/scene.h>

#include <filesystem>
#include <string>
#include <vector>

namespace Parto {

struct Model {
    std::vector<Image> textures;
    std::vector<Material> materials;
    std::vector<Mesh> meshes;
    std::vector<std::string> warnings;
};

PARTO_LOADER_EXPORT Model loadModel(const std::filesystem::path& path);

[[nodiscard]] PARTO_LOADER_EXPORT Object addModel(Scene& scene, Model model);

PARTO_LOADER_EXPORT HdrImage loadHdrImage(const std::filesystem::path& path);

PARTO_LOADER_EXPORT void saveImage(const std::filesystem::path& path, const Image& image);

}
