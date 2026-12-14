add_executable(nu_asset_cooker
    src/asset_cooker.cpp
)

target_link_libraries(nu_asset_cooker PRIVATE nu::engine)

# Shaders are compiled from Slang by shaders/CMakeLists.txt.
