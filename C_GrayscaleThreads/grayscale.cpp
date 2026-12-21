#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <iostream>
#include <vector>
#include <chrono>
#include <cstring>
#include <cstdint>
#include <windows.h> // Windows Native Threads

struct ThreadArgs {
    const unsigned char* src;
    unsigned char* dst;
    int width;
    int channels;
    int row_start;
    int row_end;
};

// Thread Worker Function for Windows API
DWORD WINAPI grayscale_worker(LPVOID param) {
    ThreadArgs* args = (ThreadArgs*)param;
    for (int y = args->row_start; y < args->row_end; y++) {
        for (int x = 0; x < args->width; x++) {
            const unsigned char* pixel = args->src + (size_t)(y * args->width + x) * args->channels;
            unsigned char r = pixel[0];
            unsigned char g = pixel[1];
            unsigned char b = pixel[2];
            unsigned char gray = (unsigned char)(0.299 * r + 0.587 * g + 0.114 * b);
            args->dst[(size_t)y * args->width + x] = gray;
        }
    }
    return 0;
}

double run_grayscale(const unsigned char* src, unsigned char* dst,
                      int width, int height, int channels, int num_threads) {
    std::vector<HANDLE> threads(num_threads);
    std::vector<ThreadArgs> args_list(num_threads);

    int base_rows = height / num_threads;
    int remainder = height % num_threads;

    auto t_start = std::chrono::high_resolution_clock::now();

    int current_row = 0;
    for (int t = 0; t < num_threads; t++) {
        int rows_for_this_thread = base_rows + (t == num_threads - 1 ? remainder : 0);
        args_list[t] = ThreadArgs{src, dst, width, channels, current_row, current_row + rows_for_this_thread};
        current_row += rows_for_this_thread;

        // Windows Thread Creation
        threads[t] = CreateThread(NULL, 0, grayscale_worker, &args_list[t], 0, NULL);
    }

    // Wait for all threads to finish
    WaitForMultipleObjects(num_threads, threads.data(), TRUE, INFINITE);

    // Close Thread Handles
    for (int t = 0; t < num_threads; t++) {
        CloseHandle(threads[t]);
    }

    auto t_end = std::chrono::high_resolution_clock::now();
    return std::chrono::duration<double, std::milli>(t_end - t_start).count();
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "Usage: " << argv[0] << " <input_image> <output_image> [thread_count | --benchmark]\n";
        return 1;
    }

    const char* input_path = argv[1];
    const char* output_path = argv[2];

    int width, height, channels;
    unsigned char* img = stbi_load(input_path, &width, &height, &channels, 0);
    if (!img) {
        std::cerr << "Failed to load image: " << input_path << " (" << stbi_failure_reason() << ")\n";
        return 1;
    }

    std::cout << "Loaded " << input_path << ": " << width << "x" << height
              << ", " << channels << " channels\n";

    std::vector<unsigned char> gray((size_t)width * height);
    bool benchmark_mode = (argc >= 4 && std::strcmp(argv[3], "--benchmark") == 0);

    if (benchmark_mode) {
        std::cout << "\n--- Benchmarking 1 to 8 threads ---\n";
        double baseline_ms = 0.0;
        for (int t = 1; t <= 8; t++) {
            double ms = run_grayscale(img, gray.data(), width, height, channels, t);
            if (t == 1) baseline_ms = ms;
            double speedup = baseline_ms / ms;
            std::cout << "Threads: " << t
                      << "\tTime: " << ms << " ms"
                      << "\tSpeedup vs 1 thread: " << speedup << "x\n";
        }
        stbi_write_png(output_path, width, height, 1, gray.data(), width);
        std::cout << "\nSaved final grayscale output to " << output_path << "\n";
    } else {
        int num_threads = (argc >= 4) ? std::atoi(argv[3]) : 4;
        if (num_threads <= 0) num_threads = 4;
        if (num_threads > height) num_threads = height;

        double ms = run_grayscale(img, gray.data(), width, height, channels, num_threads);
        std::cout << "Converted using " << num_threads << " thread(s) in " << ms << " ms\n";

        stbi_write_png(output_path, width, height, 1, gray.data(), width);
        std::cout << "Saved grayscale image to " << output_path << "\n";
    }

    stbi_image_free(img);
    return 0;
}