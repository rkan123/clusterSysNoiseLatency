// Times each 8-byte MPI_Allreduce on rank 0; writes microseconds to
// argv[2].
#ifndef _GNU_SOURCE
#define _GNU_SOURCE // needed for the pinning stuff
#endif
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <mpi.h>
#include <sched.h>
#include <vector>

int main(int argc, char **argv) {
  MPI_Init(&argc, &argv);
  int rank, size;
  MPI_Comm_rank(MPI_COMM_WORLD, &rank);
  MPI_Comm_size(MPI_COMM_WORLD, &size);
  int n = argc == 3 ? std::atoi(argv[1]) : 0;
  if (n <= 0) {
    if (!rank)
      std::cerr << "usage: " << argv[0] << " iterations outfile\n";
    MPI_Abort(MPI_COMM_WORLD, 1);
  }

  // Refuse to measure unless every rank is alone on its own core.
  MPI_Comm node;
  MPI_Comm_split_type(MPI_COMM_WORLD, MPI_COMM_TYPE_SHARED, 0, MPI_INFO_NULL,
                      &node);
  int ppn;
  std::vector<int> used(CPU_SETSIZE);
  MPI_Comm_size(node, &ppn);
  cpu_set_t set;
  if (sched_getaffinity(0, sizeof set, &set))
    MPI_Abort(MPI_COMM_WORLD, 2);
  int bad = CPU_COUNT(&set) != 1;
  for (int i = 0; i < CPU_SETSIZE; i++)
    used[i] = CPU_ISSET(i, &set) != 0;
  MPI_Allreduce(MPI_IN_PLACE, used.data(), CPU_SETSIZE, MPI_INT, MPI_SUM,
                node);
  for (int i = 0; i < CPU_SETSIZE; i++)
    bad |= used[i] > 1;
  MPI_Allreduce(MPI_IN_PLACE, &bad, 1, MPI_INT, MPI_MAX, MPI_COMM_WORLD);
  if (bad) {
    if (!rank)
      std::cerr << "bad binding: ranks share cores or are unbound\n";
    MPI_Abort(MPI_COMM_WORLD, 3);
  }
  if (!rank) {
    std::cout << "ranks " << size << " ppn " << ppn << " idle cores:";
    for (int i = 0; i < 112; i++)
      if (!used[i])
        std::cout << " " << i;
    std::cout << std::endl;
  }

  // touching memory to prevent page faults and what not
  std::vector<float> t(n, 1.0f);

  double in = 1, out = 0;
  for (int i = 0; i < 10000; i++)
    MPI_Allreduce(&in, &out, 1, MPI_DOUBLE, MPI_SUM, MPI_COMM_WORLD);
  for (int i = 0; i < n; i++) {
    double s = MPI_Wtime();
    MPI_Allreduce(&in, &out, 1, MPI_DOUBLE, MPI_SUM, MPI_COMM_WORLD);
    t[i] = (MPI_Wtime() - s) * 1e6;
  }
  if (out != size)
    MPI_Abort(MPI_COMM_WORLD, 5);
  if (!rank) {
    std::ofstream f(argv[2], std::ios::binary);
    f.write(reinterpret_cast<const char *>(t.data()), n * sizeof(float));
    f.close();
    if (!f) {
      std::perror(argv[2]);
      MPI_Abort(MPI_COMM_WORLD, 6);
    }
  }
  MPI_Finalize();
}
