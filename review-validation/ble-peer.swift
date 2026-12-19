import CoreBluetooth
import Foundation

final class Peer: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    let serviceID = CBUUID(string: "4e585052-2247-43d1-44c7-000000000001")
    let valueID = CBUUID(string: "4e585052-2247-43d1-44c7-000000000002")
    var central: CBCentralManager!
    var device: CBPeripheral?
    var cycles = 0
    var total = 0
    var cycleReads = 0
    let expected = Data(0..<20)
    override init() {
        super.init()
        central = CBCentralManager(delegate: self, queue: nil)
    }
    func fail(_ message: String) -> Never {
        print("BLE peer: failure: \(message)")
        exit(1)
    }
    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        if central.state == .poweredOn {
            central.scanForPeripherals(withServices: [serviceID])
        } else if central.state != .unknown && central.state != .resetting {
            fail("Bluetooth state \(central.state.rawValue)")
        }
    }
    func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral,
                        advertisementData: [String: Any], rssi RSSI: NSNumber) {
        central.stopScan()
        device = peripheral
        peripheral.delegate = self
        central.connect(peripheral)
    }
    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        cycleReads = 0
        peripheral.discoverServices([serviceID])
    }
    func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        fail("connect")
    }
    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        guard error == nil, let service = peripheral.services?.first(where: {$0.uuid == serviceID})
        else { fail("service discovery") }
        peripheral.discoverCharacteristics([valueID], for: service)
    }
    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        guard error == nil, let value = service.characteristics?.first(where: {$0.uuid == valueID})
        else { fail("characteristic discovery") }
        peripheral.readValue(for: value)
    }
    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        guard error == nil, characteristic.value == expected else { fail("read value differs") }
        cycleReads += 1
        total += 1
        if cycleReads < 20 { peripheral.readValue(for: characteristic) }
        else { central.cancelPeripheralConnection(peripheral) }
    }
    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        guard error == nil && cycleReads == 20 else { fail("disconnect before reads completed") }
        cycles += 1
        print("BLE peer cycle \(cycles): reads=\(total)")
        if cycles == 3 {
            print("BLE peer: connections=\(cycles) reads=\(total) failures=0")
            exit(0)
        }
        central.scanForPeripherals(withServices: [serviceID])
    }
}
let peer = Peer()
DispatchQueue.main.asyncAfter(deadline: .now() + 75) { peer.fail("timeout") }
RunLoop.main.run()
