#!/usr/bin/env python3
"""Summarize the 15 ns-3 runs and generate report figures."""
import argparse
from pathlib import Path
from itertools import product
import numpy as np
import pandas as pd
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('csv', type=Path, help='Path to raw_results.csv')
parser.add_argument('--out', type=Path, default=Path('.'), help='Output directory')
args = parser.parse_args()
args.out.mkdir(parents=True, exist_ok=True)
charts = args.out / 'charts'
charts.mkdir(exist_ok=True)

# Load and validate the experimental data
flows = pd.read_csv(args.csv)
rates = [1, 2, 5, 10, 20]
expected = set(product(rates, [1, 2, 3], [1, 2, 3, 4]))
assert len(flows) == 60
assert set(zip(flows.wan_mbps, flows.trial, flows.client)) == expected
assert (flows.measurement_s == 29).all() and (flows.drain_s == 60).all()
assert (flows.tx_packets - flows.rx_packets == flows.unreceived_packets).all()
assert np.allclose(flows.goodput_mbps, flows.payload_bytes_window * 8 / 29e6, atol=1e-6, rtol=0)
assert (flows.protocol == np.where(flows.client <= 2, 'TCP', 'UDP')).all()

# Aggregate the two flows of each protocol within each trial
records = []
for (rate, trial), group in flows.groupby(['wan_mbps', 'trial']):
    row = {'wan_mbps': rate, 'trial': trial}
    for protocol in ['TCP', 'UDP']:
        data = group[group.protocol == protocol]
        key = protocol.lower()
        row[key + '_goodput_mbps'] = data.goodput_mbps.sum()
        # Weight delay by received packets and jitter by within-flow arrival pairs
        row[key + '_delay_ms'] = np.average(data.avg_delay_ms, weights=data.rx_packets)
        row[key + '_jitter_ms'] = np.average(data.avg_jitter_ms, weights=data.rx_packets - 1)
    udp = group[group.protocol == 'UDP']
    row['udp_loss_pct'] = 100 * udp.unreceived_packets.sum() / udp.tx_packets.sum()
    row['udp_pdr_pct'] = 100 - row['udp_loss_pct']
    row['total_goodput_mbps'] = row['tcp_goodput_mbps'] + row['udp_goodput_mbps']
    row['payload_efficiency_pct'] = 100 * row['total_goodput_mbps'] / rate
    for r in group.itertuples():
        row[f'pc{r.client}_goodput_mbps'] = r.goodput_mbps
    records.append(row)
trials = pd.DataFrame(records)
trials.to_csv(args.out / 'trial_results.csv', index=False, float_format='%.6f')

# Calculate mean and sample standard deviation across three trials
summary = trials.drop(columns='trial').groupby('wan_mbps').agg(['mean', 'std'])
summary.columns = ['_'.join(c) for c in summary.columns]
summary.to_csv(args.out / 'summary_results.csv', float_format='%.6f')

# Plot measured results with one sample SD error bars
x = np.arange(len(rates))
def values(metric):
    return summary[metric + '_mean'].to_numpy(), summary[metric + '_std'].to_numpy()
def begin():
    fig, ax = plt.subplots(figsize=(8, 4.8))
    ax.set_xticks(x, [str(r) for r in rates])
    ax.set_xlabel('WAN bandwidth (Mbps)')
    ax.grid(axis='y', alpha=.25)
    ax.set_axisbelow(True)
    return fig, ax
def finish(fig, ax, title, ylabel, filename):
    ax.set_title(title, pad=12)
    ax.set_ylabel(ylabel)
    ax.set_ylim(bottom=0)
    fig.text(.5, .015, 'Mean of 3 trials; error bars = ±1 sample standard deviation', ha='center', fontsize=9)
    fig.tight_layout(rect=(0,.05,1,1))
    fig.savefig(charts / filename, dpi=300, bbox_inches='tight')
    plt.close(fig)
def line(ax, metric, label):
    y, sd = values(metric)
    ax.errorbar(x, y, yerr=sd, marker='o', capsize=4, label=label)

fig, ax = begin()
for i, protocol in enumerate(['TCP', 'UDP']):
    y, sd = values(protocol.lower() + '_goodput_mbps')
    ax.bar(x + (i-.5)*.35, y, .35, yerr=sd, capsize=4, label=protocol)
ax.legend()
finish(fig, ax, 'Application goodput by protocol', 'Aggregate goodput (Mbps)', '01_goodput.png')

fig, ax = begin()
line(ax, 'udp_loss_pct', 'UDP')
finish(fig, ax, 'UDP packet loss versus WAN bandwidth', 'Packet loss (%)', '02_udp_loss.png')

fig, ax = begin()
line(ax, 'tcp_delay_ms', 'TCP')
line(ax, 'udp_delay_ms', 'UDP')
ax.legend()
finish(fig, ax, 'Mean one-way IP packet delay', 'Packet delay (ms)', '03_delay.png')

fig, ax = begin()
line(ax, 'udp_jitter_ms', 'UDP')
finish(fig, ax, 'UDP inter-packet delay variation', 'Mean absolute delay variation (ms)', '04_udp_jitter.png')

fig, ax = begin()
for i in range(1, 5):
    y, sd = values(f'pc{i}_goodput_mbps')
    ax.bar(x + (i-2.5)*.19, y, .19, yerr=sd, capsize=3, label=f'PC {i} ({"TCP" if i <= 2 else "UDP"})')
ax.legend(ncol=2)
finish(fig, ax, 'Goodput distribution among clients', 'Per-client goodput (Mbps)', '05_flow_fairness.png')

print(summary.round(4).to_string())
print(f'Created 15 trial summaries, 5 bandwidth summaries and 5 charts in {args.out}')
