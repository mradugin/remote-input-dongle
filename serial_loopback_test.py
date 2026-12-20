#!/usr/bin/env python3
"""
Serial Loopback Test Tool
Opens two serial ports and performs bidirectional data transfer with integrity validation.
"""

import serial
import time
import threading
import argparse
import sys
import random
from typing import List, Dict, Optional
import statistics

class SerialLoopbackTest:
    def __init__(self, port1: str, port2: str, baudrate: int = 115200, 
                 timeout: float = 1.0, test_duration: int = 30, direction: str = 'both',
                 random_buffer_sizes: bool = False, min_buffer_size: int = 16, max_buffer_size: int = 2048):
        self.port1 = port1
        self.port2 = port2
        self.baudrate = baudrate
        self.timeout = timeout
        self.test_duration = test_duration
        self.direction = direction.lower()
        self.random_buffer_sizes = random_buffer_sizes
        self.min_buffer_size = min_buffer_size
        self.max_buffer_size = max_buffer_size
        
        self.serial1: Optional[serial.Serial] = None
        self.serial2: Optional[serial.Serial] = None
        
        # Statistics
        self.stats = {
            'port1_to_port2': {'bytes_sent': 0, 'bytes_received': 0, 'errors': 0, 'latencies': []},
            'port2_to_port1': {'bytes_sent': 0, 'bytes_received': 0, 'errors': 0, 'latencies': []}
        }
        
        self.running = False
        self.lock = threading.Lock()
        self.test_start_time = None
        
    def open_ports(self) -> bool:
        """Open both serial ports."""
        try:
            print(f"Opening {self.port1} at {self.baudrate} baud...")
            self.serial1 = serial.Serial(self.port1, self.baudrate, timeout=self.timeout)
            
            print(f"Opening {self.port2} at {self.baudrate} baud...")
            self.serial2 = serial.Serial(self.port2, self.baudrate, timeout=self.timeout)
            
            # Flush buffers
            self.serial1.flushInput()
            self.serial1.flushOutput()
            self.serial2.flushInput()
            self.serial2.flushOutput()
            
            print("Both ports opened successfully!")
            return True
            
        except serial.SerialException as e:
            print(f"Error opening ports: {e}")
            return False
    
    def close_ports(self):
        """Close both serial ports."""
        if self.serial1:
            self.serial1.close()
        if self.serial2:
            self.serial2.close()
        print("Ports closed.")
    
    def get_packet_size(self, default_size: int) -> int:
        """Get packet size - either fixed or random based on configuration."""
        if self.random_buffer_sizes:
            return random.randint(self.min_buffer_size, self.max_buffer_size)
        return default_size
    
    def generate_test_data(self, size: int) -> bytes:
        """Generate test data with pattern for easy validation."""
        # Create a pattern that's easy to validate
        pattern = b'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789'
        data = bytearray()
        
        for i in range(size):
            data.append(pattern[i % len(pattern)])
        
        return bytes(data)
    
    def validate_data(self, sent: bytes, received: bytes) -> bool:
        """Validate that received data matches sent data."""
        if len(sent) != len(received):
            return False
        return sent == received
    
    def port1_to_port2_worker(self):
        """Worker thread for sending data from port1 to port2."""
        default_packet_size = self.min_buffer_size
        packet_count = 0
        
        while self.running:
            try:
                # Get packet size (fixed or random)
                packet_size = self.get_packet_size(default_packet_size)
                
                # Generate test data
                test_data = self.generate_test_data(packet_size)
                start_time = time.time()
                
                # Send data
                self.serial1.write(test_data)
                self.serial1.flush()
                
                # Receive data
                received = self.serial2.read(len(test_data))
                
                if len(received) == len(test_data):
                    end_time = time.time()
                    latency = (end_time - start_time) * 1000  # Convert to ms
                    
                    # Validate data
                    if self.validate_data(test_data, received):
                        with self.lock:
                            self.stats['port1_to_port2']['bytes_sent'] += len(test_data)
                            self.stats['port1_to_port2']['bytes_received'] += len(received)
                            self.stats['port1_to_port2']['latencies'].append(latency)
                    else:
                        with self.lock:
                            self.stats['port1_to_port2']['errors'] += 1
                            print(f"Data validation failed on port1->port2, packet {packet_count} (size: {packet_size})")
                else:
                    with self.lock:
                        self.stats['port1_to_port2']['errors'] += 1
                        print(f"Data length mismatch on port1->port2: sent {len(test_data)}, received {len(received)} (expected size: {packet_size})")
                
                packet_count += 1
                #time.sleep(0.01)  # Small delay to prevent overwhelming
                
            except Exception as e:
                print(f"Error in port1->port2 worker: {e}")
                break
    
    def port2_to_port1_worker(self):
        """Worker thread for sending data from port2 to port1."""
        default_packet_size = self.min_buffer_size
        packet_count = 0
        
        while self.running:
            try:
                # Get packet size (fixed or random)
                packet_size = self.get_packet_size(default_packet_size)
                
                # Generate test data
                test_data = self.generate_test_data(packet_size)
                start_time = time.time()
                
                # Send data
                self.serial2.write(test_data)
                self.serial2.flush()
                
                # Receive data
                received = self.serial1.read(len(test_data))
                
                if len(received) == len(test_data):
                    end_time = time.time()
                    latency = (end_time - start_time) * 1000  # Convert to ms
                    
                    # Validate data
                    if self.validate_data(test_data, received):
                        with self.lock:
                            self.stats['port2_to_port1']['bytes_sent'] += len(test_data)
                            self.stats['port2_to_port1']['bytes_received'] += len(received)
                            self.stats['port2_to_port1']['latencies'].append(latency)
                    else:
                        with self.lock:
                            self.stats['port2_to_port1']['errors'] += 1
                            print(f"Data validation failed on port2->port1, packet {packet_count} (size: {packet_size})")
                else:
                    with self.lock:
                        self.stats['port2_to_port1']['errors'] += 1
                        print(f"Data length mismatch on port2->port1: sent {len(test_data)}, received {len(received)} (expected size: {packet_size})")
                
                packet_count += 1
                time.sleep(0.01)  # Small delay to prevent overwhelming
                
            except Exception as e:
                print(f"Error in port2->port1 worker: {e}")
                break
    
    def print_stats(self):
        """Print current statistics."""
        with self.lock:
            print("\n" + "="*60)
            print("CURRENT STATISTICS")
            print("="*60)
            
            # Calculate elapsed time since test started
            elapsed_time = time.time() - self.test_start_time
            
            for direction, stats in self.stats.items():
                # Only show stats for directions being tested
                if (direction == 'port1_to_port2' and self.direction in ['p1->p2', 'both']) or \
                   (direction == 'port2_to_port1' and self.direction in ['p2->p1', 'both']):
                    print(f"\n{direction.upper()}:")
                    print(f"  Bytes sent: {stats['bytes_sent']:,}")
                    print(f"  Bytes received: {stats['bytes_received']:,}")
                    print(f"  Errors: {stats['errors']}")
                    
                    if stats['latencies']:
                        avg_latency = statistics.mean(stats['latencies'])
                        min_latency = min(stats['latencies'])
                        max_latency = max(stats['latencies'])
                        print(f"  Average latency: {avg_latency:.2f} ms")
                        print(f"  Min latency: {min_latency:.2f} ms")
                        print(f"  Max latency: {max_latency:.2f} ms")
                    
                    # Calculate transfer speed based on elapsed time
                    if stats['bytes_sent'] > 0 and elapsed_time > 0:
                        speed_bps = (stats['bytes_sent'] * 8) / elapsed_time
                        speed_kbps = speed_bps / 1000
                        print(f"  Transfer speed: {speed_kbps:.2f} kbps")
            
            print("="*60)
    
    def run_test(self):
        """Run the serial test in the specified direction(s)."""
        if not self.open_ports():
            return False
        
        direction_desc = {
            'p1->p2': 'port1 -> port2',
            'p2->p1': 'port2 -> port1', 
            'both': 'bidirectional (port1 <-> port2)'
        }
        
        buffer_size_info = ""
        if self.random_buffer_sizes:
            buffer_size_info = f" (random buffer sizes: {self.min_buffer_size}-{self.max_buffer_size} bytes)"
        else:
            buffer_size_info = f" (fixed buffer sizes: {self.min_buffer_size} bytes)"
        
        print(f"\nStarting serial test: {direction_desc.get(self.direction, self.direction)}{buffer_size_info}")
        print(f"Test duration: {self.test_duration} seconds")
        print("Press Ctrl+C to stop early")
        
        self.running = True
        self.test_start_time = time.time()
        
        # Start worker threads based on direction
        threads = []
        
        if self.direction in ['p1->p2', 'both']:
            thread1 = threading.Thread(target=self.port1_to_port2_worker, daemon=True)
            thread1.start()
            threads.append(thread1)
        
        if self.direction in ['p2->p1', 'both']:
            thread2 = threading.Thread(target=self.port2_to_port1_worker, daemon=True)
            thread2.start()
            threads.append(thread2)
        
        # Main loop - print stats every second
        start_time = time.time()
        last_print_time = start_time
        
        try:
            while time.time() - start_time < self.test_duration:
                current_time = time.time()
                
                # Print stats every second
                if current_time - last_print_time >= 1.0:
                    self.print_stats()
                    last_print_time = current_time
                
                time.sleep(0.1)
                
        except KeyboardInterrupt:
            print("\nTest interrupted by user")
        
        # Stop the test
        self.running = False
        
        # Wait for threads to finish
        for thread in threads:
            thread.join(timeout=2.0)
        
        # Print final statistics
        print("\n" + "="*60)
        print("FINAL TEST RESULTS")
        print("="*60)
        self.print_stats()
        
        # Calculate overall statistics for tested directions only
        total_bytes_sent = 0
        total_bytes_received = 0
        total_errors = 0
        
        for direction, stats in self.stats.items():
            if (direction == 'port1_to_port2' and self.direction in ['p1->p2', 'both']) or \
               (direction == 'port2_to_port1' and self.direction in ['p2->p1', 'both']):
                total_bytes_sent += stats['bytes_sent']
                total_bytes_received += stats['bytes_received']
                total_errors += stats['errors']
        
        print(f"\nOVERALL RESULTS:")
        print(f"  Total bytes sent: {total_bytes_sent:,}")
        print(f"  Total bytes received: {total_bytes_received:,}")
        print(f"  Total errors: {total_errors}")
        
        if total_errors == 0:
            print("  ✅ Test PASSED - No data integrity errors")
        else:
            print("  ❌ Test FAILED - Data integrity errors detected")
        
        # Calculate overall transfer speed
        if total_bytes_sent > 0:
            actual_duration = time.time() - self.test_start_time
            total_speed_bps = (total_bytes_sent * 8) / actual_duration
            total_speed_kbps = total_speed_bps / 1000
            print(f"  Overall transfer speed: {total_speed_kbps:.2f} kbps")
            print(f"  Actual test duration: {actual_duration:.2f} seconds")
        
        self.close_ports()
        return total_errors == 0

def main():
    parser = argparse.ArgumentParser(description='Serial Loopback Test Tool')
    parser.add_argument('port1', help='First serial port (e.g., /dev/ttyUSB0 or COM1)')
    parser.add_argument('port2', help='Second serial port (e.g., /dev/ttyUSB1 or COM2)')
    parser.add_argument('-b', '--baudrate', type=int, default=115200, 
                       help='Baudrate (default: 115200)')
    parser.add_argument('-t', '--timeout', type=float, default=1.0,
                       help='Serial timeout in seconds (default: 1.0)')
    parser.add_argument('-d', '--duration', type=int, default=30,
                       help='Test duration in seconds (default: 30)')
    parser.add_argument('--direction', choices=['p1->p2', 'p2->p1', 'both'], default='both',
                       help='Test direction: p1->p2 (port1 to port2), p2->p1 (port2 to port1), or both (default: both)')
    parser.add_argument('--random-buffer-sizes', action='store_true',
                       help='Use random buffer sizes instead of fixed sizes')
    parser.add_argument('--min-buffer-size', type=int, default=16,
                       help='Minimum buffer size in bytes when using random sizes (default: 16)')
    parser.add_argument('--max-buffer-size', type=int, default=2048,
                       help='Maximum buffer size in bytes when using random sizes (default: 2048)')
    
    args = parser.parse_args()
    
    # Validate buffer size arguments
    if args.min_buffer_size > args.max_buffer_size:
        print("Error: min-buffer-size cannot be greater than max-buffer-size")
        sys.exit(1)
    
    if args.min_buffer_size < 1:
        print("Error: min-buffer-size must be at least 1")
        sys.exit(1)
    
    print("Serial Loopback Test Tool")
    print("="*40)
    print(f"Port 1: {args.port1}")
    print(f"Port 2: {args.port2}")
    print(f"Baudrate: {args.baudrate}")
    print(f"Direction: {args.direction}")
    if args.random_buffer_sizes:
        print(f"Buffer sizes: Random ({args.min_buffer_size}-{args.max_buffer_size} bytes)")
    else:
        print(f"Buffer sizes: Fixed ({args.min_buffer_size} bytes)")
    print(f"Test duration: {args.duration} seconds")
    print("="*40)
    
    # Create and run test
    test = SerialLoopbackTest(
        port1=args.port1,
        port2=args.port2,
        baudrate=args.baudrate,
        timeout=args.timeout,
        test_duration=args.duration,
        direction=args.direction,
        random_buffer_sizes=args.random_buffer_sizes,
        min_buffer_size=args.min_buffer_size,
        max_buffer_size=args.max_buffer_size
    )
    
    success = test.run_test()
    
    if success:
        print("\n✅ Test completed successfully!")
        sys.exit(0)
    else:
        print("\n❌ Test failed!")
        sys.exit(1)

if __name__ == '__main__':
    main() 