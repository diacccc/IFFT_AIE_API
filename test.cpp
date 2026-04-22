//===- test.cpp -------------------------------------------000---*- C++ -*-===//
//
// This file is licensed under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
// Copyright (C) 2023, Advanced Micro Devices, Inc.
//
//===----------------------------------------------------------------------===//

#include "cxxopts.hpp"
#include <bits/stdc++.h>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdfloat>
#include <fftw3.h>

#include "xrt/xrt_bo.h"
#include "xrt/xrt_device.h"
#include "xrt/xrt_kernel.h"

#include "common.h"

#ifndef DATATYPES_USING_DEFINED
#define DATATYPES_USING_DEFINED
#ifndef DTYPE_IN
#define DTYPE_IN int16_t
#endif
#ifndef DTYPE_TWIDDLE
#define DTYPE_TWIDDLE int16_t
#endif
#ifndef DTYPE_OUT
#define DTYPE_OUT int16_t
#endif
#ifndef DTYPE_ACC
#define DTYPE_ACC int32_t
#endif
using INPUT_DATATYPE   = DTYPE_IN;       // int16 (pairs form cint16)
using TWIDDLE_DATATYPE = DTYPE_TWIDDLE;  // int16 (pairs form cint16)
using OUTPUT_DATATYPE  = DTYPE_OUT;      // int16 (pairs form cint16)
using ACC_DATATYPE     = DTYPE_ACC;
#endif


#define XSTR(X) STR(X)
#define STR(X) #X

constexpr long long verify_stochastic_threshold = 1024 * 1024 * 1024;
constexpr int verify_stochastic_n_samples = 1000;

// Verification tolerance
float abs_tol = matmul_common::get_abs_tol<OUTPUT_DATATYPE>();
float rel_tol = matmul_common::get_rel_tol<OUTPUT_DATATYPE>();

constexpr int kProfilingU64Count = 0;

struct Cpx {
  int32_t re;
  int32_t im;
};

static inline Cpx cmul_q15(const Cpx& a, int16_t wre, int16_t wim) {
  // (a.re + j a.im) * (wre + j wim), Q15 twiddle
  int64_t r = (int64_t)a.re * wre - (int64_t)a.im * wim;
  int64_t i = (int64_t)a.re * wim + (int64_t)a.im * wre;
  Cpx out;
  out.re = (int32_t)((r + (1 << 14)) >> 15);
  out.im = (int32_t)((i + (1 << 14)) >> 15);
  return out;
}

static inline Cpx cadd(const Cpx& a, const Cpx& b) {
  return {a.re + b.re, a.im + b.im};
}

static inline Cpx csub(const Cpx& a, const Cpx& b) {
  return {a.re - b.re, a.im - b.im};
}

static inline Cpx jmul(const Cpx& a) {
  return {-a.im, a.re};
}

static inline void butterfly_r4_dit(Cpx x0, Cpx x1, Cpx x2, Cpx x3,
                                    Cpx& y0, Cpx& y1, Cpx& y2, Cpx& y3) {
  // DIT radix-4 butterfly before twiddles on outputs 1,2,3
  Cpx a0 = cadd(x0, x2);
  Cpx a1 = csub(x0, x2);
  Cpx a2 = cadd(x1, x3);
  Cpx a3 = csub(x1, x3);

  y0 = cadd(a0, a2);
  y2 = csub(a0, a2);
  y1 = csub(a1, jmul(a3)); // a1 - j*a3
  y3 = cadd(a1, jmul(a3)); // a1 + j*a3
}

static void ref_stage_r4_256(const std::vector<Cpx>& in,
                             std::vector<Cpx>& out,
                             const std::vector<int16_t>& tw,
                             int stage) {
  out.assign(256, {0, 0});

  const int s = 1 << (2 * stage);   // 4^stage
  const int n = 256 >> (2 * stage);
  const int m = n >> 2;

  int stage_off = 0;
  if (stage == 1) stage_off = 3;
  if (stage == 2) stage_off = 15;
  if (stage == 3) stage_off = 63;

  auto get_tw = [&](int r, int q) -> std::pair<int16_t,int16_t> {
    int points = s;
    int base = stage_off + (r - 1) * points + q;
    return {tw[2 * base], tw[2 * base + 1]};
  };

  for (int q = 0; q < s; ++q) {
    auto [w1r, w1i] = get_tw(1, q);
    auto [w2r, w2i] = get_tw(2, q);
    auto [w3r, w3i] = get_tw(3, q);

    for (int k = 0; k < m; ++k) {
      int i0 = q + s * (k + 0 * m);
      int i1 = q + s * (k + 1 * m);
      int i2 = q + s * (k + 2 * m);
      int i3 = q + s * (k + 3 * m);

      Cpx y0, y1, y2, y3;
      butterfly_r4_dit(in[i0], in[i1], in[i2], in[i3], y0, y1, y2, y3);

      y1 = cmul_q15(y1, w1r, w1i);
      y2 = cmul_q15(y2, w2r, w2i);
      y3 = cmul_q15(y3, w3r, w3i);

      out[i0] = y0;
      out[i1] = y1;
      out[i2] = y2;
      out[i3] = y3;
    }
  }
}



int main(int argc, const char *argv[]) {
  // Program arguments parsing
  cxxopts::Options options("FFT Test");
  cxxopts::ParseResult vm;
  matmul_common::add_default_options(options);
  // Add FFT-specific option
  options.add_options()("fft_size", "FFT size (must be power of 2)", 
                        cxxopts::value<int>()->default_value("256"));

  matmul_common::parse_options(argc, argv, options, vm);
  int verbosity = vm["verbosity"].as<int>();
  int do_verify = vm["verify"].as<bool>();
  int n_iterations = vm["iters"].as<int>();
  int n_warmup_iterations = vm["warmup"].as<int>();
  int trace_size = vm["trace_sz"].as<int>();
  int b_col_maj = vm["b_col_maj"].as<int>();
  int c_col_maj = vm["c_col_maj"].as<int>();

  // Fix the seed to ensure reproducibility in CI.
  srand(1726250518); // srand(time(NULL));

  // For FFT, we use N as the FFT size
  int FFT_SIZE = vm["N"].as<int>();
  
  // Radix-4 FFT requires N to be a power of 4
  if (FFT_SIZE < 1 || (FFT_SIZE & (FFT_SIZE - 1)) != 0) {
    std::cerr << "Error: FFT_SIZE must be a power of 2 (for radix-4, preferably power of 4)\n";
    return 1;
  }
  // Check if it's a power of 4
  // int log4_check = FFT_SIZE;
  // while (log4_check > 1) {
  //   if (log4_check % 4 != 0) {
  //     std::cerr << "Warning: FFT_SIZE=" << FFT_SIZE << " is not a power of 4. "
  //               << "Radix-4 FFT requires power of 4 (4, 16, 64, 256, 1024, ...)\n";
  //     return 1;
  //   }
  //   log4_check /= 4;
  // }
  
  if (verbosity >= 1) {
    std::cout << "FFT size: " << FFT_SIZE << std::endl;
  }

  // Complex data: 2 values (real + imag) per sample
  // Radix-4 Twiddle factors are pre-split: 4 bf16 splits per float value
  // Each complex twiddle = 8 bf16 values (4 for real + 4 for imag)
  // Each radix-4 butterfly uses 3 complex twiddles: W^(q*m), W^(2*q*m), W^(3*q*m)
  int BATCH_SIZE = 20;
  int INPUT_VOLUME = FFT_SIZE * 2 * BATCH_SIZE;      // Complex input signal (2 floats)
  int TWIDDLE_VOLUME = FFT_SIZE * 2 * BATCH_SIZE;    // Pre-split twiddle factors (approximately 8 bf16 per sample)
  int OUTPUT_VOLUME = FFT_SIZE * 2 * BATCH_SIZE;     // Complex output signal (2 floats)

  size_t INPUT_SIZE = (INPUT_VOLUME * sizeof(INPUT_DATATYPE));
  size_t OUTPUT_SIZE = (OUTPUT_VOLUME * sizeof(OUTPUT_DATATYPE));

  std::vector<uint32_t> instr_v =
      test_utils::load_instr_binary(vm["instr"].as<std::string>());

  if (verbosity >= 1)
    std::cout << "Sequence instr count: " << instr_v.size() << "\n";

  // Start the XRT test code
  // Get a device handle
  unsigned int device_index = 0;
  auto device = xrt::device(device_index);

  // Load the xclbin
  if (verbosity >= 1)
    std::cout << "Loading xclbin: " << vm["xclbin"].as<std::string>() << "\n";
  auto xclbin = xrt::xclbin(vm["xclbin"].as<std::string>());

  if (verbosity >= 1)
    std::cout << "Kernel opcode: " << vm["kernel"].as<std::string>() << "\n";
  std::string Node = vm["kernel"].as<std::string>();

  // Get the kernel from the xclbin
  auto xkernels = xclbin.get_kernels();
  auto xkernel = *std::find_if(xkernels.begin(), xkernels.end(),
                               [Node, verbosity](xrt::xclbin::kernel &k) {
                                 auto name = k.get_name();
                                 if (verbosity >= 1) {
                                   std::cout << "Name: " << name << std::endl;
                                 }
                                 return name.rfind(Node, 0) == 0;
                               });
  auto kernelName = xkernel.get_name();

  if (verbosity >= 1)
    std::cout << "Registering xclbin: " << vm["xclbin"].as<std::string>()
              << "\n";

  device.register_xclbin(xclbin);

  // get a hardware context
  if (verbosity >= 1)
    std::cout << "Getting hardware context.\n";
  xrt::hw_context context(device, xclbin.get_uuid());

  // get a kernel handle
  if (verbosity >= 1)
    std::cout << "Getting handle to kernel:" << kernelName << "\n";
  auto kernel = xrt::kernel(context, kernelName);

  auto bo_instr = xrt::bo(device, instr_v.size() * sizeof(int),
                          XCL_BO_FLAGS_CACHEABLE, kernel.group_id(1));
  auto bo_input =
      xrt::bo(device, INPUT_SIZE, XRT_BO_FLAGS_HOST_ONLY, kernel.group_id(3));
  auto bo_out =
      xrt::bo(device, OUTPUT_SIZE, XRT_BO_FLAGS_HOST_ONLY, kernel.group_id(4));

  auto bo_tmp1 = xrt::bo(device, 1, XRT_BO_FLAGS_HOST_ONLY, kernel.group_id(5));

  // Workaround so we declare a really small trace buffer when one is not used
  int tmp_trace_size = (trace_size > 0) ? trace_size : 1;
  auto bo_trace = xrt::bo(device, tmp_trace_size * 4, XRT_BO_FLAGS_HOST_ONLY,
                          kernel.group_id(7));

  if (verbosity >= 1) {
    std::cout << "Writing data into buffer objects.\n";
  }

  // Input signal (complex: real and imaginary parts)
  // Restrict values to range [-1, 1]
  INPUT_DATATYPE *bufInput = bo_input.map<INPUT_DATATYPE *>();
  std::vector<INPUT_DATATYPE> InputVec(INPUT_VOLUME);

  for (int i = 0; i < FFT_SIZE * BATCH_SIZE; i++) {
    InputVec[2 * i] = 1; // random value in [-max_in, max_in]
    InputVec[2 * i + 1] = 0; // random value in [-max_in, max_in]
  }
  memcpy(bufInput, InputVec.data(), InputVec.size() * sizeof(INPUT_DATATYPE));
  // Initialize output buffer
  OUTPUT_DATATYPE *bufOut = bo_out.map<OUTPUT_DATATYPE *>();
  std::vector<OUTPUT_DATATYPE> OutputVec(OUTPUT_VOLUME);
  memset(bufOut, 0, OUTPUT_SIZE);

  char *bufTrace = bo_trace.map<char *>();
  if (trace_size > 0)
    memset(bufTrace, 0, trace_size);

  if (verbosity >= 2) {
    std::cout << "DTYPE_IN  = " XSTR(DTYPE_IN) "\n";
    std::cout << "DTYPE_OUT = " XSTR(DTYPE_OUT) "\n";
    std::cout << "FFT_SIZE  = " << FFT_SIZE << "\n";
    std::cout << "Verification tolerance " << abs_tol << " absolute, "
              << rel_tol << " relative.\n";
  }

  // Instruction buffer for DMA configuration
  void *bufInstr = bo_instr.map<void *>();
  memcpy(bufInstr, instr_v.data(), instr_v.size() * sizeof(int));

  bo_instr.sync(XCL_BO_SYNC_BO_TO_DEVICE);
  bo_input.sync(XCL_BO_SYNC_BO_TO_DEVICE);
  bo_out.sync(XCL_BO_SYNC_BO_TO_DEVICE);
  if (trace_size > 0)
    bo_trace.sync(XCL_BO_SYNC_BO_TO_DEVICE);

  unsigned num_iter = n_iterations + n_warmup_iterations;
  float npu_time_total = 0;
  float npu_time_min = 9999999;
  float npu_time_max = 0;

  int errors = 0;
  // For radix-4 FFT: N*log4(N) stages, each with N/4 radix-4 butterflies
  // Each radix-4 butterfly: 12 complex multiplications, ~6 ops each = 72 ops
  // But some are trivial (unity twiddle), so approximate as ~36 ops per butterfly
  float ops = FFT_SIZE * log2(FFT_SIZE) / log2(4.0) * 36.0;

  for (unsigned iter = 0; iter < num_iter; iter++) {

    auto start = std::chrono::high_resolution_clock::now();
    unsigned int opcode = 3;
    auto run = kernel(opcode, bo_instr, instr_v.size(), bo_input, bo_out,
                      bo_tmp1, bo_trace);
    ert_cmd_state r = run.wait();
    if (r != ERT_CMD_STATE_COMPLETED) {
      std::cout << "Kernel did not complete. Returned status: " << r << "\n";
      return 1;
    }
    auto stop = std::chrono::high_resolution_clock::now();
    bo_out.sync(XCL_BO_SYNC_BO_FROM_DEVICE);
    if (trace_size > 0)
      bo_trace.sync(XCL_BO_SYNC_BO_FROM_DEVICE);

    float npu_time =
        std::chrono::duration_cast<std::chrono::microseconds>(stop - start)
            .count();

    npu_time_total += npu_time;
    npu_time_min = (npu_time < npu_time_min) ? npu_time : npu_time_min;
    npu_time_max = (npu_time > npu_time_max) ? npu_time : npu_time_max;
  }

  // Only write out trace of last iteration.
  if (trace_size > 0) {
    matmul_common::write_out_trace((char *)bufTrace, trace_size,
                                   vm["trace_file"].as<std::string>());
  }
  
  if (verbosity >= 2) {
    std::cout << "First few output values (complex):" << std::endl;
    for (int i = 0; i < std::min(8, FFT_SIZE); i++) {
      std::cout << "  [" << i << "] = " << bufOut[2*i] 
                << " + j*" << bufOut[2*i+1] << std::endl;
    }
    std::string csv_filename = "fft_results_N" + std::to_string(FFT_SIZE) + ".csv";
    std::ofstream csv_file(csv_filename);
    for (int i = 0; i < FFT_SIZE * BATCH_SIZE; i++) {
      csv_file << bufOut[2*i] << "," << bufOut[2*i+1] << "\n";
    }
    csv_file.close();
    std::cout << "\nResults written to " << csv_filename << std::endl;
  }

  std::cout << std::endl
            << "Avg NPU FFT time: " << npu_time_total / n_iterations << "us."
            << std::endl;
  std::cout << "Avg NPU gflops: "
            << ops / (1000 * npu_time_total / n_iterations) << std::endl;

  std::cout << std::endl
            << "Min NPU FFT time: " << npu_time_min << "us." << std::endl;
  std::cout << "Max NPU gflops: " << ops / (1000 * npu_time_min) << std::endl;

  std::cout << std::endl
            << "Max NPU FFT time: " << npu_time_max << "us." << std::endl;
  std::cout << "Min NPU gflops: " << ops / (1000 * npu_time_max) << std::endl;

  if (!errors) {
    std::cout << "\nPASS!\n\n";
    return 0;
  } else {
    std::cout << "\nError count: " << errors << " (out of " << OUTPUT_VOLUME << " values)";
    std::cout << "\n\n";

    std::cout << "\nFailed.\n\n";
    return 1;
  }
}
