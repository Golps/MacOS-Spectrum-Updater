import Foundation
@main enum LogTests {
 static func main() throws {
  var checks = 0
  func require(_ value: Bool) { precondition(value); checks += 1 }
  var formatter = UpdateLogFormatter()
  require(formatter.ingest("Image: /Volumes/Fixture/Folder With Spaces/update.bin\nReading 3").isEmpty)
  let events = formatter.ingest("2/64\nValidated: CRC32\nUSB failure 0xe000\nBackup: /private/tmp/backup.bin\nBackup SHA256: abc\n")
  require(events.count == 4)
  require(events[0].text == "Reading firmware · 50%" && events[0].tone == .information)
  require(events[1].tone == .success && events[2].tone == .error && events[3].tone == .success)
  require(!events.contains { $0.text.contains("/Volumes/") || $0.text.contains("/private/") })
  require(UpdateLogFormatter.event("[{\"registry_id\":\"1\",\"product\":\"VIA\"}]")?.text == "USB connection found (1)")
  require(UpdateLogFormatter.event("[]")?.text == "No compatible USB connection found")
  require(UpdateLogFormatter.safe("Cannot read \"/Volumes/Fixture/Some Folder/file.bin\" safely.") == "Cannot read  [file] safely.")
  require(!UpdateLogFormatter.safe("Failure at /Volumes/Fixture/Some Folder/file.bin").contains("/Volumes/"))
  require(UpdateLogFormatter.operation("flash-usb").text == "Starting backup and installation")
  require(UpdateLogFormatter.event("FW2 appears blank. No backup saved. Nothing erased.")?.tone == .error)
  require(UpdateLogFormatter.event("FW2 read check failed. Nothing erased.")?.tone == .error)
  require(UpdateLogFormatter.event("Flash-access enable: requested=80 observed=00. Before=00 attempt=1 elapsed=250 ms since ISP preflight began.")?.tone == .information)
  require(UpdateLogFormatter.operation("install-v107").text.contains("factory V107"))
  require(UpdateLogFormatter.event("Rechecking 2097152/8388608")?.text == "Checking the reconnected monitor · 25%")
  require(UpdateLogFormatter.event("V107 stopped before programming. Nothing programmed.")?.tone == .error)
  require(UpdateLogFormatter.event("Comparing 1048576/2097152")?.text == "Checking what was already written · 50%")
  require(UpdateLogFormatter.event("FW2 is incomplete. Run repair to write FW2 again.")?.tone == .error)
  require(UpdateLogFormatter.event("USB connection lost while writing. Reconnect USB.")?.tone == .error)
  require(UpdateLogFormatter.event("USB connection restored. Continuing the same write.")?.tone == .information)
  require(UpdateLogFormatter.event("Factory copy: complete, SHA256 abc")?.text == "Factory firmware is complete")
  require(UpdateLogFormatter.operation("install-custom").text.contains("custom") && UpdateLogFormatter.operation("repair").text.contains("repair"))
  require(formatter.ingest("Programming completed").isEmpty)
  require(formatter.ingest("", finish: true).count == 1)
  require(formatter.ingest("", finish: true).isEmpty)
  print("{\"assertions\":\(checks),\"hardware_access\":false,\"result\":\"passed\"}")
 }
}
