#include <parto/modelloader.h>
#include <parto/renderjob.h>
#include <parto/scene.h>

#include <exception>
#include <filesystem>
#include <iostream>
#include <utility>

namespace {

const std::filesystem::path modelFolder = PARTO_MODELS_DIR;

void addPiece(Parto::Scene& scene, const std::filesystem::path& file, Parto::Vec3 square) {
    Parto::Model model = Parto::loadModel(modelFolder / file);
    for (Parto::Mesh& mesh : model.meshes) {
        for (Parto::Vec3& position : mesh.positions) {
            position += square;
        }
    }
    Parto::addModel(scene, std::move(model));
}

}

int main() {
    Parto::Scene scene;
    scene.setCamera({.position = {0.0f, 0.55f, 5.6f}, .lookAt = {0.0f, 0.5f, -0.3f}, .verticalFov = 30});
    scene.setSkyIntensity(0.05f);

    scene.addLight({
                    .type = Parto::LightType::Spot,
                    .color = {1.0f, 0.16f, 0.18f},
                    .intensity = 120,
                    .position = {-1.9f, 6.0f, 1.2f},
                    .direction = {0.4f, -6.0f, -0.7f},
                    .innerConeAngle = 9,
                    .outerConeAngle = 26,
                    });
    scene.addLight({
                    .type = Parto::LightType::Spot,
                    .color = {0.85f, 0.92f, 1.0f},
                    .intensity = 150,
                    .position = {1.9f, 6.0f, 0.4f},
                    .direction = {-0.4f, -6.0f, -0.9f},
                    .innerConeAngle = 9,
                    .outerConeAngle = 26,
                    });

    try {
        Parto::addModel(scene, Parto::loadModel(modelFolder / "cracked-marble-chessboard.glb"));
        addPiece(scene, "white-marble-pawn.glb", {-1.5f, 0.0f, 0.5f});
        addPiece(scene, "black-marble-king.glb", {1.5f, 0.0f, -0.5f});

        Parto::RenderJob job{{.width = 1280, .height = 720, .title = "chess scene"}};
        job.setScene(&scene);
        job.run();
    }
    catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
