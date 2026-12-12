#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/csma-module.h"
#include "ns3/applications-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/traffic-control-module.h"

#include <array>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <string>

using namespace ns3;
using namespace std;

// Capture application bytes at the end of the measurement window
void CaptureBytes(ApplicationContainer sinks, array<uint64_t, 4>* bytes)
{
    for (uint32_t i = 0; i < sinks.GetN(); i++)
    {
        Ptr<PacketSink> sink = DynamicCast<PacketSink>(sinks.Get(i));
        (*bytes)[i] = sink->GetTotalRx();
    }
}

int main(int argc, char* argv[])
{
    // Experimental parameters
    string wanRate = "5Mbps";
    string csvFile = "../results/phase4.csv";
    uint64_t trial = 1;
    double drainTime = 5.0;

    CommandLine cmd;
    cmd.AddValue("wanRate", "WAN bandwidth", wanRate);
    cmd.AddValue("trial", "Random run number", trial);
    cmd.AddValue("csvFile", "CSV output path", csvFile);
    cmd.AddValue("drainTime", "Drain period in seconds", drainTime);
    cmd.Parse(argc, argv);

    if (trial == 0 || drainTime <= 0.0)
    {
        cerr << "Trial must be positive and drainTime must exceed zero\n";
        return 1;
    }

    // Reproducible random application start offsets
    RngSeedManager::SetSeed(12345);
    RngSeedManager::SetRun(trial);
    Ptr<UniformRandomVariable> offset = CreateObject<UniformRandomVariable>();
    offset->SetStream(10000);

    // Explicit TCP congestion control algorithm
    Config::SetDefault("ns3::TcpL4Protocol::SocketType",
                       TypeIdValue(TypeId::LookupByName("ns3::TcpCubic")));

    // Create network nodes
    NodeContainer clients, routers, servers;
    clients.Create(4);
    routers.Create(2);
    servers.Create(2);

    NodeContainer allNodes;
    allNodes.Add(clients);
    allNodes.Add(routers);
    allNodes.Add(servers);

    // Group office and server LAN nodes
    NodeContainer officeLan, serverLan;
    officeLan.Add(clients);
    officeLan.Add(routers.Get(0));
    serverLan.Add(routers.Get(1));
    serverLan.Add(servers);

    // Configure shared Ethernet-like LANs
    CsmaHelper csma;
    csma.SetChannelAttribute("DataRate", StringValue("100Mbps"));
    csma.SetChannelAttribute("Delay", TimeValue(MicroSeconds(1)));
    NetDeviceContainer officeDevices = csma.Install(officeLan);
    NetDeviceContainer serverDevices = csma.Install(serverLan);

    // Configure WAN link and device queues
    PointToPointHelper wan;
    wan.SetDeviceAttribute("DataRate", StringValue(wanRate));
    wan.SetChannelAttribute("Delay", StringValue("10ms"));
    wan.SetQueue("ns3::DropTailQueue", "MaxSize", StringValue("1p"));
    NetDeviceContainer wanDevices = wan.Install(routers);

    // Install TCP/IP stack
    InternetStackHelper internet;
    internet.Install(allNodes);

    // Install FIFO queue discs before IPv4 address assignment
    TrafficControlHelper trafficControl;
    trafficControl.SetRootQueueDisc("ns3::FifoQueueDisc",
                                    "MaxSize", StringValue("100p"));
    QueueDiscContainer wanQueues = trafficControl.Install(wanDevices);

    // Assign office LAN addresses
    Ipv4AddressHelper address;
    address.SetBase("192.168.1.0", "255.255.255.0");
    Ipv4InterfaceContainer officeInterfaces = address.Assign(officeDevices);

    // Assign WAN addresses
    address.SetBase("10.0.0.0", "255.255.255.252");
    Ipv4InterfaceContainer wanInterfaces = address.Assign(wanDevices);

    // Assign server LAN addresses
    address.SetBase("192.168.2.0", "255.255.255.0");
    Ipv4InterfaceContainer serverInterfaces = address.Assign(serverDevices);

    Ipv4GlobalRoutingHelper::PopulateRoutingTables();

    // Simulation timing and traffic settings
    const double startTime = 1.0;
    const double stopTime = 30.0;
    const double simulationTime = stopTime + drainTime;
    const double measurementDuration = stopTime - startTime;
    const uint32_t packetSize = 1000;
    const string udpRate = "1Mbps";
    const double wanMbps = DataRate(wanRate).GetBitRate() / 1e6;

    ApplicationContainer sinks;
    array<double, 4> sourceStarts{};
    array<uint64_t, 4> windowBytes{};

    cout << fixed << setprecision(6);
    cout << "\n===== NETWORK CONFIGURATION =====\n";
    cout << "Total nodes: " << allNodes.GetN() << '\n';
    cout << "WAN bandwidth: " << wanRate << '\n';
    cout << "WAN delay: 10 ms\n";
    cout << "WAN queue disc: FIFO (100 packets per direction)\n";
    cout << "WAN device queue: DropTail (1 packet per direction)\n";
    cout << "TCP algorithm: CUBIC\n";
    cout << "Trial: " << trial << '\n';
    cout << "Drain period: " << drainTime << " s\n";

    cout << "\nOffice LAN:\n";
    for (uint32_t i = 0; i < clients.GetN(); i++)
    {
        cout << "PC " << i + 1 << ": " << officeInterfaces.GetAddress(i) << '\n';
    }
    cout << "Office Router: " << officeInterfaces.GetAddress(4) << '\n';
    cout << "WAN: " << wanInterfaces.GetAddress(0) << " -> "
         << wanInterfaces.GetAddress(1) << '\n';
    cout << "Remote Router: " << serverInterfaces.GetAddress(0) << '\n';
    cout << "TCP Server: " << serverInterfaces.GetAddress(1) << '\n';
    cout << "UDP Server: " << serverInterfaces.GetAddress(2) << '\n';

    cout << "\n===== TRAFFIC CONFIGURATION =====\n";
    cout << "UDP payload rate per client: " << udpRate << '\n';
    cout << "Measurement window: " << startTime << " to " << stopTime << " s\n";

    // Install two TCP and two UDP flows
    for (uint32_t i = 0; i < 4; i++)
    {
        bool tcp = i < 2;
        uint16_t port = 5001 + i;
        string factory = tcp ? "ns3::TcpSocketFactory" : "ns3::UdpSocketFactory";
        Ipv4Address destination = serverInterfaces.GetAddress(tcp ? 1 : 2);

        PacketSinkHelper sink(factory, InetSocketAddress(Ipv4Address::GetAny(), port));
        sinks.Add(sink.Install(servers.Get(tcp ? 0 : 1)));

        ApplicationContainer source;
        if (tcp)
        {
            // Continuous TCP file transfer
            BulkSendHelper bulk(factory, InetSocketAddress(destination, port));
            bulk.SetAttribute("MaxBytes", UintegerValue(0));
            bulk.SetAttribute("SendSize", UintegerValue(packetSize));
            source = bulk.Install(clients.Get(i));
        }
        else
        {
            // Constant-rate UDP application
            OnOffHelper udp(factory, InetSocketAddress(destination, port));
            udp.SetAttribute("DataRate", StringValue(udpRate));
            udp.SetAttribute("PacketSize", UintegerValue(packetSize));
            udp.SetAttribute("OnTime", StringValue("ns3::ConstantRandomVariable[Constant=1000]"));
            udp.SetAttribute("OffTime", StringValue("ns3::ConstantRandomVariable[Constant=0]"));
            source = udp.Install(clients.Get(i));
        }

        sourceStarts[i] = startTime + offset->GetValue(0.0, 0.15);
        source.Start(Seconds(sourceStarts[i]));
        source.Stop(Seconds(stopTime));

        cout << "PC " << i + 1 << " (" << (tcp ? "TCP" : "UDP")
             << ") -> " << destination << ':' << port
             << ", starts at " << sourceStarts[i] << " s\n";
    }

    // Keep receivers active throughout the drain period
    sinks.Start(Seconds(0.0));
    sinks.Stop(Seconds(simulationTime));
    Simulator::Schedule(Seconds(stopTime), &CaptureBytes, sinks, &windowBytes);

    // Install IP-layer flow monitoring
    FlowMonitorHelper flowHelper;
    Ptr<FlowMonitor> monitor = flowHelper.InstallAll();

    cout << "\n===== RUNNING SIMULATION =====\n";
    Simulator::Stop(Seconds(simulationTime));
    Simulator::Run();
    monitor->CheckForLostPackets();

    Ptr<Ipv4FlowClassifier> classifier =
        DynamicCast<Ipv4FlowClassifier>(flowHelper.GetClassifier());
    auto stats = monitor->GetFlowStats();
    map<uint16_t, FlowId> forwardFlows;

    // Select the four forward application flows only
    for (const auto& entry : stats)
    {
        auto tuple = classifier->FindFlow(entry.first);
        if (tuple.destinationPort < 5001 || tuple.destinationPort > 5004)
        {
            continue;
        }
        uint32_t i = tuple.destinationPort - 5001;
        bool tcp = i < 2;
        if (tuple.protocol == (tcp ? 6 : 17) &&
            tuple.sourceAddress == officeInterfaces.GetAddress(i) &&
            tuple.destinationAddress == serverInterfaces.GetAddress(tcp ? 1 : 2))
        {
            forwardFlows.emplace(tuple.destinationPort, entry.first);
        }
    }

    if (forwardFlows.size() != 4)
    {
        cerr << "Expected 4 forward flows, found " << forwardFlows.size() << '\n';
        Simulator::Destroy();
        return 1;
    }

    // Create CSV header only for an empty or new file
    ifstream existing(csvFile);
    bool needsHeader = !existing.good() || existing.peek() == ifstream::traits_type::eof();
    existing.close();
    ofstream csv(csvFile, ios::app);
    if (!csv)
    {
        cerr << "Cannot open CSV: " << csvFile << '\n';
        Simulator::Destroy();
        return 1;
    }
    if (needsHeader)
    {
        csv << "wan_mbps,trial,client,protocol,port,source_start_s,measurement_s,drain_s,"
            << "tx_packets,rx_packets,unreceived_packets,flowmonitor_lost_packets,"
            << "udp_pdr_pct,udp_loss_pct,avg_delay_ms,avg_jitter_ms,"
            << "payload_bytes_window,payload_bytes_final,goodput_mbps,last_rx_s\n";
    }
    csv << fixed << setprecision(6);

    double tcpGoodput = 0.0;
    double udpGoodput = 0.0;
    uint64_t udpTx = 0;
    uint64_t udpRx = 0;
    const double missing = numeric_limits<double>::quiet_NaN();

    cout << "\n===== PER-FLOW PERFORMANCE =====\n";
    for (uint32_t i = 0; i < 4; i++)
    {
        bool tcp = i < 2;
        uint16_t port = 5001 + i;
        const auto& s = stats.at(forwardFlows.at(port));
        Ptr<PacketSink> sink = DynamicCast<PacketSink>(sinks.Get(i));
        uint64_t finalBytes = sink->GetTotalRx();
        uint64_t unreceived = s.txPackets >= s.rxPackets ? s.txPackets - s.rxPackets : 0;

        // Packet delivery metrics apply to UDP datagrams
        double pdr = !tcp && s.txPackets > 0 ? 100.0 * s.rxPackets / s.txPackets : missing;
        double loss = !tcp && s.txPackets > 0 ? 100.0 * unreceived / s.txPackets : missing;
        double delay = s.rxPackets > 0 ? 1000.0 * s.delaySum.GetSeconds() / s.rxPackets : missing;
        double jitter = s.rxPackets > 1 ? 1000.0 * s.jitterSum.GetSeconds() / (s.rxPackets - 1) : missing;
        double goodput = windowBytes[i] * 8.0 / (measurementDuration * 1e6);
        double lastRx = s.rxPackets > 0 ? s.timeLastRxPacket.GetSeconds() : missing;

        if (tcp)
        {
            tcpGoodput += goodput;
        }
        else
        {
            udpGoodput += goodput;
            udpTx += s.txPackets;
            udpRx += s.rxPackets;
        }

        cout << "\nPC " << i + 1 << " (" << (tcp ? "TCP" : "UDP") << ")\n";
        cout << "IP packets transmitted: " << s.txPackets << '\n';
        cout << "IP packets received: " << s.rxPackets << '\n';
        cout << "IP packets not received by simulation end: " << unreceived << '\n';
        if (!tcp)
        {
            cout << "UDP delivery ratio: " << pdr << "%\n";
            cout << "UDP loss rate: " << loss << "%\n";
        }
        cout << "Average IP delay: " << delay << " ms\n";
        cout << "Average IP jitter: " << jitter << " ms\n";
        cout << "Payload bytes at 30 s: " << windowBytes[i] << '\n';
        cout << "Payload bytes after drain: " << finalBytes << '\n';
        cout << "Application goodput: " << goodput << " Mbps\n";
        cout << "Last IP packet arrival: " << lastRx << " s\n";

        csv << wanMbps << ',' << trial << ',' << i + 1 << ','
            << (tcp ? "TCP" : "UDP") << ',' << port << ','
            << sourceStarts[i] << ',' << measurementDuration << ',' << drainTime << ','
            << s.txPackets << ',' << s.rxPackets << ',' << unreceived << ',' << s.lostPackets << ','
            << pdr << ',' << loss << ',' << delay << ',' << jitter << ','
            << windowBytes[i] << ',' << finalBytes << ',' << goodput << ',' << lastRx << '\n';
    }
    csv.close();

    // Aggregate application goodput and UDP delivery
    double totalGoodput = tcpGoodput + udpGoodput;
    cout << "\n===== AGGREGATE PERFORMANCE =====\n";
    cout << "Total TCP goodput: " << tcpGoodput << " Mbps\n";
    cout << "Total UDP goodput: " << udpGoodput << " Mbps\n";
    cout << "Total application goodput: " << totalGoodput << " Mbps\n";
    cout << "Payload efficiency: " << 100.0 * totalGoodput / wanMbps << "%\n";
    if (udpTx > 0)
    {
        cout << "Aggregate UDP delivery ratio: " << 100.0 * udpRx / udpTx << "%\n";
        cout << "Aggregate UDP loss rate: " << 100.0 * (udpTx - udpRx) / udpTx << "%\n";
    }

    // Check WAN buffering at simulation end
    cout << "\n===== DRAIN CHECK =====\n";
    for (uint32_t i = 0; i < wanDevices.GetN(); i++)
    {
        Ptr<PointToPointNetDevice> device = DynamicCast<PointToPointNetDevice>(wanDevices.Get(i));
        cout << (i == 0 ? "Office -> Remote" : "Remote -> Office")
             << ": FIFO=" << wanQueues.Get(i)->GetNPackets()
             << ", device queue=" << device->GetQueue()->GetNPackets() << '\n';
    }
    cout << "\nCSV appended: " << csvFile << '\n';
    Simulator::Destroy();
    cout << "===== SIMULATION COMPLETE =====\n";
    return 0;
}
