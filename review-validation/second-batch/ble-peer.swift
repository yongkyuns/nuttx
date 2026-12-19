import CoreBluetooth
import Foundation

final class Peer: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    let serviceID = CBUUID(string: "4e585052-2247-43d1-44c7-000000000011")
    let valueID = CBUUID(string: "4e585052-2247-43d1-44c7-000000000012")
    let lengths = [1, 3, 20]
    var central: CBCentralManager!
    var device: CBPeripheral?
    var value: CBCharacteristic?
    var requests = 0
    var commands = 0
    var cycles = 0
    var requestIndex = 0
    var commandIndex = 0
    var confirmed = false

    override init() {
        super.init()
        central = CBCentralManager(delegate: self, queue: nil)
    }

    func fail(_ message: String) -> Never {
        print("BLE peer failure: \(message)")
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
        requestIndex = 0
        commandIndex = 0
        confirmed = false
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
        guard error == nil, let characteristic = service.characteristics?.first(where: {$0.uuid == valueID})
        else { fail("characteristic discovery") }
        value = characteristic
        sendRequest(peripheral)
    }

    func payload(_ start: UInt8, _ count: Int) -> Data {
        Data((0..<count).map { start + UInt8($0) })
    }

    func sendRequest(_ peripheral: CBPeripheral) {
        guard let value else { fail("missing characteristic") }
        peripheral.writeValue(payload(0x10,lengths[requestIndex]), for: value, type: .withResponse)
    }

    func peripheral(_ peripheral: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic, error: Error?) {
        guard error == nil else { fail("write request") }
        requests += 1
        requestIndex += 1
        if requestIndex < lengths.count { sendRequest(peripheral) }
        else { sendCommands(peripheral) }
    }

    func sendCommands(_ peripheral: CBPeripheral) {
        guard let value else { fail("missing characteristic") }
        while commandIndex < lengths.count && peripheral.canSendWriteWithoutResponse {
            peripheral.writeValue(payload(0x40,lengths[commandIndex]), for: value, type: .withoutResponse)
            commandIndex += 1
            commands += 1
        }
        if commandIndex == lengths.count { peripheral.readValue(for: value) }
    }

    func peripheralIsReady(toSendWriteWithoutResponse peripheral: CBPeripheral) {
        if requestIndex == lengths.count && commandIndex < lengths.count { sendCommands(peripheral) }
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        guard error == nil, characteristic.value == Data([0x5a]) else { fail("read marker") }
        confirmed = true
        central.cancelPeripheralConnection(peripheral)
    }

    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        guard confirmed, error == nil else { fail("unexpected disconnect") }
        cycles += 1
        print("BLE peer cycle \(cycles): requests=\(requests) commands=\(commands)")
        if cycles == 3 { exit(0) }
        central.scanForPeripherals(withServices: [serviceID])
    }
}
let peer=Peer()
DispatchQueue.main.asyncAfter(deadline:.now()+75) { peer.fail("timeout") }
RunLoop.main.run()
