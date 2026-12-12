
# NS-3 Network Simulation

## Overview

This project evaluates the performance of concurrent TCP
and UDP traffic across a shared WAN connection using ns-3.49.

The simulation investigates how changing WAN bandwidth
affects network congestion, packet delivery, goodput,
end-to-end delay, jitter and flow fairness.

## Network Topology

- 4 client computers
- 2 routers
- 2 destination servers
- 2 Ethernet LANs
- 1 shared WAN connection
- 2 concurrent TCP flows
- 2 concurrent UDP flows

## Technologies Used

- C++
- Python
- Bash
- ns-3.49
- WSL Ubuntu
- FlowMonitor
- Pandas
- Matplotlib

## Experimental Configuration

| Parameter | Value |
|---|---|
| LAN bandwidth | 100 Mbps |
| WAN bandwidth | 1, 2, 5, 10, 20 Mbps |
| WAN propagation delay | 10 ms |
| TCP congestion control | CUBIC |
| UDP rate per client | 1 Mbps |
| FIFO queue capacity | 100 packets |
| Trials per configuration | 3 |
| Total simulations | 15 |
| Total flow records | 60 |

## Repository Structure

    source/   - C++ simulation
    scripts/  - Experiment automation and analysis
    results/  - Raw and summarized experimental data
    charts/   - Performance graphs
    logs/     - Individual simulation logs
    report/   - Final project report

## Reproducing the Experiment

Install ns-3.49 in:

    ~/NetworkSimulation/ns-3.49

From this repository, copy the simulation source and scripts:

    mkdir -p ~/NetworkSimulation/scripts
    cp source/network-performance.cc \
        ~/NetworkSimulation/ns-3.49/scratch/
    cp scripts/* ~/NetworkSimulation/scripts/

Navigate to the simulator directory:

    cd ~/NetworkSimulation/ns-3.49

Build the simulation:

    ./ns3 build

Run all 15 experiments:

    bash ../scripts/run_experiments.sh

Generate the performance charts:

    python3 ../scripts/plot_results.py \
        ../results/raw_results.csv --out ..

Python dependencies include NumPy, Pandas and Matplotlib.

## Results

Increasing WAN bandwidth improved TCP goodput and reduced
UDP packet loss and end-to-end delay.

The experiment also demonstrated unequal bandwidth
allocation between concurrent flows under severe congestion.

### Application Goodput

![Application Goodput](charts/01_goodput.png)

### UDP Packet Loss

![UDP Packet Loss](charts/02_udp_loss.png)

### End-to-End Delay

![End-to-End Delay](charts/03_delay.png)

### UDP Jitter

![UDP Jitter](charts/04_udp_jitter.png)

### Flow Fairness

![Flow Fairness](charts/05_flow_fairness.png)

## Contributors

- Tristan Grote

## Project Purpose

Academic network simulation project designed to evaluate
transport-layer performance under varying network capacity.
