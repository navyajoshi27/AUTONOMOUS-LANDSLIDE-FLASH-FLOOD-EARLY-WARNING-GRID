#include <iostream>
#include <iomanip>
#include <vector>
#include <map>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <cstring>
#include <string>
#include <queue>
#include <functional>
#include <limits>
#include <ctime>
#include <cmath>
#include <memory>
#include <cstddef>

// ALF-EWG: Autonomous Landslide & Flash-Flood Early Warning Grid
// Standard: C++17. All sensor readings are simulated; this is an academic prototype.

namespace DisasterCore {
namespace Sensors {

struct GeoCoordinate {
    double latitude{0.0}, longitude{0.0};
    GeoCoordinate& normalize() { // return by reference
        latitude = std::max(-90.0, std::min(90.0, latitude));
        longitude = std::max(-180.0, std::min(180.0, longitude));
        return *this;
    }
};

struct Telemetry {
    double rainfallMmPerHour{0};
    double slopeAngle{0};
    double soilSaturation{0};       // percentage
    double vibrationHz{0};
    double riverLevelM{0};
    double tiltDegrees{0};
};

inline double clamp01(double value) { return std::max(0.0, std::min(1.0, value)); }
inline double computeHazardIndex(double rainfall, double slopeAngle) {
    const double rainScore = clamp01(rainfall / 120.0);
    const double slopeScore = clamp01(slopeAngle / 60.0);
    return 100.0 * (0.65 * rainScore + 0.35 * slopeScore);
}
inline double computeHazardIndex(float soilSaturation, float vibrationHz) {
    const double soilScore = clamp01(soilSaturation / 100.0);
    const double vibrationScore = clamp01(vibrationHz / 30.0);
    return 100.0 * (0.70 * soilScore + 0.30 * vibrationScore);
}
inline double computeFloodIndex(double rainfall, double riverLevel) {
    return 100.0 * (0.45 * clamp01(rainfall / 120.0) + 0.55 * clamp01(riverLevel / 8.0));
}

class TelemetryBuffer {
    double* values_;
    std::size_t size_;
public:
    explicit TelemetryBuffer(std::size_t n = 6) : values_(new double[n]()), size_(n) {}
    TelemetryBuffer(const TelemetryBuffer& other) : values_(new double[other.size_]), size_(other.size_) {
        std::copy(other.values_, other.values_ + size_, values_); // deep copy
    }
    TelemetryBuffer& operator=(const TelemetryBuffer& other) {
        if (this != &other) {
            double* fresh = new double[other.size_];
            std::copy(other.values_, other.values_ + other.size_, fresh);
            delete[] values_; values_ = fresh; size_ = other.size_;
        }
        return *this;
    }
    ~TelemetryBuffer() { delete[] values_; }
    std::size_t size() const { return size_; }
    double& operator[](std::size_t i) { if (i >= size_) throw std::out_of_range("TelemetryBuffer index"); return values_[i]; }
    double operator[](std::size_t i) const { if (i >= size_) throw std::out_of_range("TelemetryBuffer index"); return values_[i]; }
    void load(const Telemetry& t) {
        if (size_ < 6) throw std::logic_error("Buffer requires six telemetry slots");
        values_[0]=t.rainfallMmPerHour; values_[1]=t.slopeAngle; values_[2]=t.soilSaturation;
        values_[3]=t.vibrationHz; values_[4]=t.riverLevelM; values_[5]=t.tiltDegrees;
    }
};

class TelemetryAuditor;
class SensorStation {
    int id_;
    std::string region_;
    GeoCoordinate location_;
    Telemetry metrics_;
    double hazard_;
    static int activeStations_;
    friend class TelemetryAuditor;
public:
    SensorStation(int id=0, const std::string& region="Unassigned", GeoCoordinate loc={})
        : id_(id), region_(region), location_(loc.normalize()), hazard_(0) { ++activeStations_; }
    SensorStation(const SensorStation& s) : id_(s.id_), region_(s.region_), location_(s.location_), metrics_(s.metrics_), hazard_(s.hazard_) { ++activeStations_; }
    ~SensorStation() { --activeStations_; }
    SensorStation& update(const Telemetry& t) { metrics_=t; hazard_=std::max({computeHazardIndex(t.rainfallMmPerHour,t.slopeAngle), computeHazardIndex(static_cast<float>(t.soilSaturation),static_cast<float>(t.vibrationHz)), computeFloodIndex(t.rainfallMmPerHour,t.riverLevelM)}); return *this; }
    const std::string& region() const { return region_; }
    int id() const { return id_; }
    double hazard() const { return hazard_; }
    const GeoCoordinate& location() const { return location_; }
    static int activeCount() { return activeStations_; }
    bool operator>(const SensorStation& rhs) const { return hazard_ > rhs.hazard_; }
    friend SensorStation operator+(const SensorStation& a, const SensorStation& b) {
        SensorStation combined(0, a.region_ + " + " + b.region_);
        combined.hazard_ = (a.hazard_ + b.hazard_) / 2.0;
        combined.metrics_.rainfallMmPerHour = std::max(a.metrics_.rainfallMmPerHour,b.metrics_.rainfallMmPerHour);
        return combined;
    }
    friend std::ostream& operator<<(std::ostream& os, const SensorStation& s) {
        return os << std::left << std::setw(5) << s.id_ << std::setw(18) << s.region_
                  << std::right << std::fixed << std::setprecision(1) << std::setw(9) << s.hazard_;
    }
    friend std::istream& operator>>(std::istream& is, SensorStation& s) {
        Telemetry t; is >> t.rainfallMmPerHour >> t.slopeAngle >> t.soilSaturation >> t.vibrationHz >> t.riverLevelM >> t.tiltDegrees;
        if (is) s.update(t);
        return is;
    }
};
int SensorStation::activeStations_ = 0;

class TelemetryAuditor {
public:
    static void audit(const SensorStation& s) {
        std::cout << "[AUDIT] Station " << s.id_ << " raw metrics: rain=" << s.metrics_.rainfallMmPerHour
                  << " mm/h, soil=" << s.metrics_.soilSaturation << "%, vibration=" << s.metrics_.vibrationHz
                  << " Hz, river=" << s.metrics_.riverLevelM << " m\n";
    }
};

class SensorFailureException : public std::exception {
    std::string message_;
public: explicit SensorFailureException(const std::string& m):message_(m){}
    const char* what() const noexcept override { return message_.c_str(); }
};
class TelemetryChecksumMismatch : public std::exception {
public: const char* what() const noexcept override { return "Telemetry checksum mismatch: record rejected."; }
};
class ThresholdOverflowException : public std::exception {
public: const char* what() const noexcept override { return "Threshold overflow: sensor value is outside supported range."; }
};

} // Sensors

namespace Alerts {
enum class AlertLevel : int { LOW=0, MODERATE=1, HIGH=2, CRITICAL=3 };
inline const char* alertName(AlertLevel a) {
    switch(a) { case AlertLevel::LOW:return "LOW"; case AlertLevel::MODERATE:return "MODERATE"; case AlertLevel::HIGH:return "HIGH"; default:return "CRITICAL"; }
}
class EarlyWarningSiren {
    std::string zone_;
    AlertLevel level_;
    static AlertLevel globalLevel_;
public:
    explicit EarlyWarningSiren(std::string zone="Unknown"):zone_(std::move(zone)),level_(AlertLevel::LOW){}
    void activate(AlertLevel l) { level_=l; if (static_cast<int>(l)>static_cast<int>(globalLevel_)) globalLevel_=l;
        if(l>=AlertLevel::HIGH) std::cout << "\n>>> SIREN SIMULATION: " << alertName(l) << " ALERT for " << zone_ << " <<<\n";
    }
    AlertLevel level() const { return level_; }
    static AlertLevel globalLevel() { return globalLevel_; }
    static void resetGlobal() { globalLevel_=AlertLevel::LOW; }
};
AlertLevel EarlyWarningSiren::globalLevel_ = AlertLevel::LOW;
} // Alerts
} // DisasterCore

// Root of virtual-inheritance diamond.
class DisasterTelemetryDevice {
protected: std::string deviceCode_;
public:
    explicit DisasterTelemetryDevice(std::string code="NODE-00"):deviceCode_(std::move(code)){}
    virtual ~DisasterTelemetryDevice() = default;
};
class SolarPoweredNode : virtual public DisasterTelemetryDevice {
protected: double batteryPercent_{100};
public: void setBattery(double p) { batteryPercent_=p; }
};
class WirelessLoRaTransceiver : virtual public DisasterTelemetryDevice {
protected: int signalStrength_{90};
public: void setSignal(int s) { signalStrength_=s; }
};

class PowerSubsystem {
    double batteryPercent_;
public:
    explicit PowerSubsystem(double p=100):batteryPercent_(p){}
    bool operational() const { return batteryPercent_ >= 10.0; }
    double battery() const { return batteryPercent_; }
};

class BaseSensorNode : public SolarPoweredNode, public WirelessLoRaTransceiver {
protected:
    int stationId_;
    std::string region_;
    DisasterCore::Sensors::TelemetryBuffer buffer_;
    PowerSubsystem power_; // containership: independent component object
    double hazard_{0};
public:
    BaseSensorNode(int id, std::string region, std::string code)
        : DisasterTelemetryDevice(std::move(code)), stationId_(id), region_(std::move(region)), buffer_(6), power_(100) {}
    virtual ~BaseSensorNode() = default;
    virtual void readTelemetry() = 0;
    virtual void evaluateThreshold() = 0;
    virtual std::string sensorType() const = 0;
    double hazard() const { return hazard_; }
    int stationId() const { return stationId_; }
    const std::string& region() const { return region_; }
};

class AutonomousHybridProbe : public BaseSensorNode {
    DisasterCore::Sensors::Telemetry current_;
public:
    AutonomousHybridProbe(int id, const std::string& region, const std::string& code)
        : DisasterTelemetryDevice(code), BaseSensorNode(id,region,code) {}
    void readTelemetry() override {
        // Deterministic sample telemetry for a repeatable academic demonstration.
        std::cout << "[SENSOR] " << deviceCode_ << " sampled telemetry for " << region_ << ".\n";
    }
    void setTelemetry(const DisasterCore::Sensors::Telemetry& t) { current_=t; buffer_.load(t); }
    void evaluateThreshold() override {
        if(!power_.operational()) throw DisasterCore::Sensors::SensorFailureException("Probe battery critically low.");
        if(current_.rainfallMmPerHour<0 || current_.soilSaturation<0 || current_.soilSaturation>100 || current_.riverLevelM<0)
            throw DisasterCore::Sensors::ThresholdOverflowException();
        const double land = std::max(DisasterCore::Sensors::computeHazardIndex(current_.rainfallMmPerHour,current_.slopeAngle),
                                     DisasterCore::Sensors::computeHazardIndex(static_cast<float>(current_.soilSaturation),static_cast<float>(current_.vibrationHz)));
        const double flood = DisasterCore::Sensors::computeFloodIndex(current_.rainfallMmPerHour,current_.riverLevelM);
        hazard_ = std::max(land,flood);
    }
    std::string sensorType() const override { return "Hybrid landslide/flood probe"; }
};

namespace DisasterCore { namespace Alerts {
class EvacuationPriority {
public:
    bool operator()(const std::pair<std::string,double>& a, const std::pair<std::string,double>& b) const { return a.second > b.second; }
};
} }

// Binary record is deliberately fixed-size and trivially copyable.
struct IncidentRecord {
    int stationId;
    double hazard;
    int alertLevel;
    char region[48];
    unsigned int checksum;
    unsigned int committed;
};

class IncidentLogger {
    std::string filename_;
    static unsigned int checksum(const IncidentRecord& r) {
        unsigned int sum=2166136261u;
        const unsigned char* p=reinterpret_cast<const unsigned char*>(&r);
        for(std::size_t i=0;i<offsetof(IncidentRecord,checksum);++i) sum=(sum^p[i])*16777619u;
        return sum;
    }
public:
    explicit IncidentLogger(std::string file="incident_history.bin"):filename_(std::move(file)){}
    bool append(const IncidentRecord& input) {
        std::fstream file(filename_,std::ios::binary|std::ios::in|std::ios::out);
        if(!file) { std::ofstream create(filename_,std::ios::binary); create.close(); file.open(filename_,std::ios::binary|std::ios::in|std::ios::out); }
        if(!file) throw DisasterCore::Sensors::SensorFailureException("Unable to open incident log.");
        file.seekp(0,std::ios::end); const std::streampos start=file.tellp();
        IncidentRecord record=input; record.committed=0xA11F00D1u; record.checksum=checksum(record);
        file.write(reinterpret_cast<const char*>(&record),sizeof(record)); file.flush();
        if(!file) { file.clear(); file.seekp(start); IncidentRecord blank{}; file.write(reinterpret_cast<const char*>(&blank),sizeof(blank)); file.flush(); return false; }
        // Read-after-write verification. seekg()/seekp() implement a simple transaction check.
        file.seekg(start); IncidentRecord verify{}; file.read(reinterpret_cast<char*>(&verify),sizeof(verify));
        if(!file || verify.committed!=0xA11F00D1u || verify.checksum!=checksum(verify)) {
            file.clear(); file.seekp(start); IncidentRecord blank{}; file.write(reinterpret_cast<const char*>(&blank),sizeof(blank)); file.flush(); return false;
        }
        return true;
    }
    std::vector<IncidentRecord> readAll() const {
        std::vector<IncidentRecord> records; std::ifstream file(filename_,std::ios::binary); IncidentRecord r{};
        while(file.read(reinterpret_cast<char*>(&r),sizeof(r))) if(r.committed==0xA11F00D1u) { if(r.checksum!=checksum(r)) throw DisasterCore::Sensors::TelemetryChecksumMismatch(); records.push_back(r); }
        return records;
    }
};

std::ostream& tableHeader(std::ostream& os) { return os << std::left << std::setw(7) << "ID" << std::setw(20) << "REGION" << std::right << std::setw(12) << "HAZARD" << "\n" << std::string(39,'-') << "\n"; }
std::ostream& tableRow(std::ostream& os) { return os << std::fixed << std::setprecision(1); }

template<typename T>
class PriorityDispatchQueue {
    std::priority_queue<T> queue_;
public:
    void push(const T& value) { queue_.push(value); }
    bool empty() const { return queue_.empty(); }
    T pop() { if(queue_.empty()) throw std::runtime_error("Dispatch queue is empty"); T v=queue_.top(); queue_.pop(); return v; }
    std::size_t size() const { return queue_.size(); }
};

DisasterCore::Alerts::AlertLevel classify(double h) {
    using DisasterCore::Alerts::AlertLevel;
    if(h>=80) return AlertLevel::CRITICAL;
    if(h>=60) return AlertLevel::HIGH;
    if(h>=35) return AlertLevel::MODERATE;
    return AlertLevel::LOW;
}

void printBanner() {
    std::cout << "\n==============================================================\n"
              << "  ALF-EWG | AUTONOMOUS LANDSLIDE & FLASH-FLOOD WARNING GRID\n"
              << "==============================================================\n";
}
void runDemonstration() {
    using namespace DisasterCore::Sensors;
    using namespace DisasterCore::Alerts;
    printBanner();
    std::vector<SensorStation> stations;
    std::map<std::string,double> regionalRisk;
    std::vector<std::unique_ptr<BaseSensorNode>> probeOwners; // owns memory safely
    std::vector<BaseSensorNode*> probes; // required base-pointer vector for runtime dispatch
    probeOwners.emplace_back(new AutonomousHybridProbe(101,"Rishikesh Sector","HYB-101"));
    probeOwners.emplace_back(new AutonomousHybridProbe(102,"Joshimath Sector","HYB-102"));
    probeOwners.emplace_back(new AutonomousHybridProbe(103,"Chamoli Sector","HYB-103"));
    for (const auto& owner : probeOwners) probes.push_back(owner.get());

    const Telemetry samples[] = {
        {82,38,86,18,6.4,3.2},
        {46,28,68,11,4.1,1.8},
        {110,52,94,26,7.5,4.0}
    };
    const std::string names[] = {"Rishikesh Sector","Joshimath Sector","Chamoli Sector"};
    std::vector<std::pair<std::string,double>> evacuation;
    PriorityDispatchQueue<std::pair<double,std::string>> dispatchQueue;
    IncidentLogger logger;

    std::cout << "\n[1] CYCLICAL SENSOR SWEEP (runtime polymorphism)\n";
    for(std::size_t i=0;i<probes.size();++i) {
        try {
            auto* probe=probes[i];
            auto* hybrid=dynamic_cast<AutonomousHybridProbe*>(probe);
            hybrid->setTelemetry(samples[i]);
            probe->readTelemetry();
            probe->evaluateThreshold();
            const double risk=probe->hazard();
            SensorStation station(static_cast<int>(101+i),names[i],GeoCoordinate{30.0+i*0.1,78.0+i*0.1});
            station.update(samples[i]);
            stations.push_back(station);
            regionalRisk[names[i]]=risk;
            evacuation.push_back({names[i],risk});
            dispatchQueue.push({risk,names[i]});
            EarlyWarningSiren siren(names[i]);
            const AlertLevel level=classify(risk);
            siren.activate(level);
            IncidentRecord record{}; record.stationId=probe->stationId(); record.hazard=risk;
            record.alertLevel=static_cast<int>(level); std::strncpy(record.region,names[i].c_str(),sizeof(record.region)-1);
            if(logger.append(record)) std::cout << "[LOG] Incident committed to binary history.\n";
            else std::cout << "[LOG] Transaction rolled back; record not committed.\n";
        } catch(const std::exception& ex) { std::cout << "[EXCEPTION] " << ex.what() << "\n"; }
    }

    std::cout << "\n[2] REGIONAL HAZARD DASHBOARD\n"; tableRow(std::cout); tableHeader(std::cout);
    std::for_each(stations.begin(),stations.end(),[](const SensorStation& s){ std::cout << s << "\n"; });
    std::cout << "\n[3] FRIEND-CLASS TELEMETRY AUDIT\n";
    if(!stations.empty()) TelemetryAuditor::audit(stations.back());
    std::cout << "\n[4] OPERATOR OVERLOADING (+ and >)\n";
    if(stations.size()>=2) { SensorStation regional=stations[0]+stations[1]; std::cout << "Combined cluster: " << regional << "\n";
        std::cout << "Higher hazard station: " << (stations[0]>stations[1]?stations[0]:stations[1]) << "\n"; }
    std::cout << "\n[5] PRIORITY-BASED EVACUATION ROUTING (highest risk first)\n";
    std::sort(evacuation.begin(),evacuation.end(),EvacuationPriority{});
    while(!dispatchQueue.empty()) { const auto next=dispatchQueue.pop(); std::cout << "  -> " << std::setw(20) << std::left << next.second << " risk=" << std::fixed << std::setprecision(1) << next.first << "\n"; }
    std::cout << "\n[6] PERSISTED INCIDENT HISTORY\n";
    const auto history=logger.readAll();
    for(const auto& r:history) std::cout << "  Incident #" << r.stationId << " | " << r.region << " | " << alertName(static_cast<AlertLevel>(r.alertLevel)) << " | " << r.hazard << "\n";
    std::cout << "\nNetwork active station objects: " << SensorStation::activeCount() << "\n";
    std::cout << "Global highest alert: " << alertName(EarlyWarningSiren::globalLevel()) << "\n";
    std::cout << "\nNOTE: This is a simulated academic prototype, not a certified life-safety system.\n";
}

void interactiveMenu() {
    using namespace DisasterCore::Sensors;
    int choice=0;
    do {
        std::cout << "\n---------------- ALF-EWG MAIN MENU ----------------\n"
                  << "1. Run complete sensor-grid demonstration\n"
                  << "2. Calculate landslide risk (rainfall + slope)\n"
                  << "3. Calculate soil/vibration risk\n"
                  << "4. View saved incident history\n"
                  << "5. Exit\nSelect option: ";
        if(!(std::cin>>choice)) { std::cin.clear(); std::cin.ignore(std::numeric_limits<std::streamsize>::max(),'\n'); choice=0; }
        try {
            if(choice==1) runDemonstration();
            else if(choice==2) { double rain,slope; std::cout << "Enter rainfall (mm/hour) and slope angle (degrees): "; std::cin>>rain>>slope;
                if(rain<0 || slope<0) throw ThresholdOverflowException();
                double h=computeHazardIndex(rain,slope);
                std::cout << "Landslide hazard index: " << std::fixed << std::setprecision(2) << h << "/100 => " << DisasterCore::Alerts::alertName(classify(h)) << "\n"; }
            else if(choice==3) { double soil,vib; std::cout << "Enter soil saturation (%) and vibration (Hz): "; std::cin>>soil>>vib;
                if(soil<0 || soil>100 || vib<0) throw ThresholdOverflowException();
                double h=computeHazardIndex(static_cast<float>(soil),static_cast<float>(vib));
                std::cout << "Soil-vibration hazard index: " << std::fixed << std::setprecision(2) << h << "/100 => " << DisasterCore::Alerts::alertName(classify(h)) << "\n"; }
            else if(choice==4) { IncidentLogger log; auto records=log.readAll(); std::cout << "Valid incident records: " << records.size() << "\n";
                for(const auto& r:records) std::cout << r.stationId << " | " << r.region << " | " << r.hazard << " | " << DisasterCore::Alerts::alertName(static_cast<DisasterCore::Alerts::AlertLevel>(r.alertLevel)) << "\n"; }
            else if(choice==5) std::cout << "Exiting ALF-EWG. Stay safe.\n";
            else if(choice!=0) std::cout << "Invalid selection. Try again.\n";
        } catch(const std::exception& ex) { std::cout << "[ERROR] " << ex.what() << "\n"; }
    } while(choice!=5);
}

int main() {
    printBanner();
    std::cout << "Academic simulation | CIC-211 | OOP Using C++\n";
    interactiveMenu();
    return 0;
}
