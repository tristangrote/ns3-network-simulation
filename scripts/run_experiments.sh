
#!/usr/bin/env bash

set -euo pipefail

# Project directories
cd "$HOME/NetworkSimulation/ns-3.49"

mkdir -p ../results ../logs

# Experiment parameters
rates=(1 2 5 10 20)
trials=(1 2 3)
drain=60

csv="../results/raw_results.csv"

# Preserve previous results
if [[ -f "$csv" ]]; then
    cp "$csv" "${csv}.$(date +%Y%m%d-%H%M%S).bak"
fi

# Initialize clean dataset
rm -f "$csv"

# Compile simulation
./ns3 build

completed=0
total=15

# Execute parameter sweep
for rate in "${rates[@]}"
do
    for trial in "${trials[@]}"
    do
        echo ""
        echo "========================================"
        echo "WAN bandwidth: ${rate} Mbps"
        echo "Trial: ${trial}"
        echo "========================================"

        log="../logs/${rate}Mbps_trial${trial}.txt"

        ./ns3 run "scratch/network-performance \
            --wanRate=${rate}Mbps \
            --trial=${trial} \
            --drainTime=${drain} \
            --csvFile=${csv}" | tee "$log"

        completed=$((completed + 1))

        echo "Progress: ${completed}/${total}"
    done
done

# Verify dataset size
lines=$(wc -l < "$csv")

echo ""
echo "===== EXPERIMENT SUMMARY ====="
echo "Completed simulations: $completed"
echo "CSV lines: $lines"
echo "Results: $csv"

if [[ "$lines" -eq 61 ]]; then
    echo "PASS: All 60 flow records collected"
else
    echo "ERROR: Unexpected number of CSV rows"
    exit 1
fi
