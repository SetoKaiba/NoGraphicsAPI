#include "example_support.hpp"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

using namespace gpu;

void read_binary_file(const char* path, Span<byte> data) noexcept
{
    FILE* file = fopen(path, "rb");
    assert(file);
    fread(data.data, 1, data.size, file);
    fclose(file);
}

#if !defined(__EMSCRIPTEN__)
void run_example_loop(void* window, ExampleFrameFn frame_fn, void* user_data) noexcept
{
    while (pump_example_window(window))
        frame_fn(user_data);
}
#endif
