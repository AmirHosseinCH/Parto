add_executable(PartoViewer
	main.cpp)

target_link_libraries(PartoViewer PRIVATE Parto::RenderJob Parto::Loader)
