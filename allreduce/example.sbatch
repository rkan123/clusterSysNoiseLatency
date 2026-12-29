#!/bin/bash
# Submit with: sbatch -N 4 example.sbatch
# More than 16 nodes also needs: --qos=dcgp_qos_bprod
#SBATCH -p dcgp_usr_prod
#SBATCH -A <your_account>
#SBATCH --ntasks-per-node=112 --exclusive
#SBATCH -t 10
#SBATCH -J allred
#SBATCH -o allred-%j.log
module load openmpi
N=$SLURM_NNODES
all=$(seq -s, 0 111)
most=$(for c in $(seq 0 111); do ((c % 14 != 13)) && echo $c; done | paste -sd,) # leave last core per numa region
for r in 1 2 3; do
  for p in 112 104; do
    [ $p = 112 ] && map=$all || map=$most
    srun -N$N -n$((N * p)) --ntasks-per-node=$p --cpu-bind=map_cpu:$map \
      ./allreduce 1000000 ar-N$N-p$p-r$r.f32
    echo "N$N p$p r$r rc=$?"
  done
done
