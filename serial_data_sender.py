#!/usr/bin/env python3
"""
Serial Data Sender
Continuously sends data to a specified serial port with various data patterns.
"""

import serial
import time
import threading
import argparse
import sys
import random
import signal
from typing import Optional, Callable
from datetime import datetime

class SerialDataSender:
    def __init__(self, port: str, baudrate: int = 115200, timeout: float = 1.0,
                 data_type: str = 'random', packet_size: int = 64, 
                 interval: float = 0.01, pattern: str = None):
        self.port = port
        self.baudrate = baudrate
        self.timeout = timeout
        self.data_type = data_type.lower()
        self.packet_size = packet_size
        self.interval = interval
        self.pattern = pattern
        
        self.serial_conn: Optional[serial.Serial] = None
        self.running = False
        self.lock = threading.Lock()
        
        # Statistics
        self.stats = {
            'packets_sent': 0,
            'bytes_sent': 0,
            'start_time': None,
            'last_packet_time': None
        }
        
        # Data generators
        self.data_generators = {
            'random': self._generate_random_data,
            'sequential': self._generate_sequential_data,
            'pattern': self._generate_pattern_data,
            'text': self._generate_text_data,
            'binary': self._generate_binary_data
        }
        
        # Setup signal handler for graceful shutdown
        signal.signal(signal.SIGINT, self._signal_handler)
        signal.signal(signal.SIGTERM, self._signal_handler)
    
    def _signal_handler(self, signum, frame):
        """Handle interrupt signals for graceful shutdown."""
        print(f"\nReceived signal {signum}, shutting down gracefully...")
        self.stop()
    
    def _generate_random_data(self, size: int) -> bytes:
        """Generate random data."""
        return bytes([random.randint(0, 255) for _ in range(size)])
    
    def _generate_sequential_data(self, size: int) -> bytes:
        """Generate sequential data (0, 1, 2, 3, ...)."""
        return bytes([i % 256 for i in range(size)])
    
    def _generate_pattern_data(self, size: int) -> bytes:
        """Generate data based on custom pattern."""
        if not self.pattern:
            self.pattern = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
        
        pattern_bytes = self.pattern.encode('utf-8')
        data = bytearray()
        
        for i in range(size):
            data.append(pattern_bytes[i % len(pattern_bytes)])
        
        return bytes(data)
    
    def _generate_text_data(self, size: int) -> bytes:
        """Generate readable text data."""
        text = "Hello, Serial World! This is test data being sent continuously. "
        text_bytes = text.encode('utf-8')
        data = bytearray()
        
        for i in range(size):
            data.append(text_bytes[i % len(text_bytes)])
        
        return bytes(data)
    
    def _generate_binary_data(self, size: int) -> bytes:
        """Generate binary data with specific patterns."""
        # Create a mix of patterns: alternating 0xAA and 0x55
        data = bytearray()
        for i in range(size):
            if i % 2 == 0:
                data.append(0xAA)
            else:
                data.append(0x55)
        return bytes(data)
    
    def open_port(self) -> bool:
        """Open the serial port."""
        try:
            print(f"Opening {self.port} at {self.baudrate} baud...")
            self.serial_conn = serial.Serial(
                self.port, 
                self.baudrate, 
                timeout=self.timeout,
                write_timeout=self.timeout
            )
            
            # Flush buffers
            self.serial_conn.flushInput()
            self.serial_conn.flushOutput()
            
            print("Port opened successfully!")
            return True
            
        except serial.SerialException as e:
            print(f"Error opening port: {e}")
            return False
    
    def close_port(self):
        """Close the serial port."""
        if self.serial_conn:
            self.serial_conn.close()
            print("Port closed.")
    
    def send_data(self):
        """Send data continuously."""
        if self.data_type not in self.data_generators:
            print(f"Error: Unknown data type '{self.data_type}'")
            print(f"Available types: {', '.join(self.data_generators.keys())}")
            return False
        
        data_generator = self.data_generators[self.data_type]
        
        print(f"Starting to send {self.data_type} data...")
        print(f"Packet size: {self.packet_size} bytes")
        print(f"Interval: {self.interval} seconds")
        print("Press Ctrl+C to stop")
        print("-" * 50)
        
        self.running = True
        self.stats['start_time'] = time.time()
        
        try:
            while self.running:
                # Generate data
                data = data_generator(self.packet_size)
                
                # Send data
                try:
                    bytes_written = self.serial_conn.write(data)
                    self.serial_conn.flush()
                    
                    # Update statistics
                    with self.lock:
                        self.stats['packets_sent'] += 1
                        self.stats['bytes_sent'] += bytes_written
                        self.stats['last_packet_time'] = time.time()
                    
                except serial.SerialTimeoutException:
                    print("Warning: Serial write timeout")
                except Exception as e:
                    print(f"Error sending data: {e}")
                    break
                
                # Wait for next transmission
                time.sleep(self.interval)
                
        except KeyboardInterrupt:
            print("\nInterrupted by user")
        
        self.running = False
        return True
    
    def print_stats(self):
        """Print current statistics."""
        with self.lock:
            if not self.stats['start_time']:
                return
            
            current_time = time.time()
            elapsed_time = current_time - self.stats['start_time']
            
            if elapsed_time > 0:
                packets_per_sec = self.stats['packets_sent'] / elapsed_time
                bytes_per_sec = self.stats['bytes_sent'] / elapsed_time
                bps = bytes_per_sec * 8
                kbps = bps / 1000
                
                print(f"\rPackets: {self.stats['packets_sent']:,} | "
                      f"Bytes: {self.stats['bytes_sent']:,} | "
                      f"Rate: {packets_per_sec:.1f} pkt/s | "
                      f"Speed: {kbps:.1f} kbps", end='', flush=True)
    
    def stats_worker(self):
        """Worker thread to print statistics periodically."""
        while self.running:
            self.print_stats()
            time.sleep(1.0)  # Print stats every second
    
    def run(self):
        """Run the data sender."""
        if not self.open_port():
            return False
        
        # Start statistics thread
        stats_thread = threading.Thread(target=self.stats_worker, daemon=True)
        stats_thread.start()
        
        # Start sending data
        success = self.send_data()
        
        # Print final statistics
        print("\n" + "="*60)
        print("FINAL STATISTICS")
        print("="*60)
        
        with self.lock:
            if self.stats['start_time']:
                total_time = time.time() - self.stats['start_time']
                print(f"Total packets sent: {self.stats['packets_sent']:,}")
                print(f"Total bytes sent: {self.stats['bytes_sent']:,}")
                print(f"Total time: {total_time:.2f} seconds")
                
                if total_time > 0:
                    avg_packets_per_sec = self.stats['packets_sent'] / total_time
                    avg_bytes_per_sec = self.stats['bytes_sent'] / total_time
                    avg_bps = avg_bytes_per_sec * 8
                    avg_kbps = avg_bps / 1000
                    
                    print(f"Average packet rate: {avg_packets_per_sec:.2f} packets/second")
                    print(f"Average data rate: {avg_kbps:.2f} kbps")
        
        self.close_port()
        return success
    
    def stop(self):
        """Stop the data sender."""
        self.running = False

def main():
    parser = argparse.ArgumentParser(description='Serial Data Sender - Continuously send data to a serial port')
    parser.add_argument('port', help='Serial port (e.g., /dev/ttyUSB0, COM1, /dev/cu.usbserial-*)')
    parser.add_argument('-b', '--baudrate', type=int, default=115200, 
                       help='Baudrate (default: 115200)')
    parser.add_argument('-t', '--timeout', type=float, default=1.0,
                       help='Serial timeout in seconds (default: 1.0)')
    parser.add_argument('-d', '--data-type', choices=['random', 'sequential', 'pattern', 'text', 'binary'], 
                       default='random', help='Type of data to send (default: random)')
    parser.add_argument('-s', '--packet-size', type=int, default=64,
                       help='Packet size in bytes (default: 64)')
    parser.add_argument('-i', '--interval', type=float, default=0.01,
                       help='Interval between packets in seconds (default: 0.01)')
    parser.add_argument('-p', '--pattern', type=str,
                       help='Custom pattern for pattern data type (default: ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789)')
    
    args = parser.parse_args()
    
    # Validate arguments
    if args.packet_size < 1:
        print("Error: packet-size must be at least 1")
        sys.exit(1)
    
    if args.interval < 0:
        print("Error: interval must be non-negative")
        sys.exit(1)
    
    print("Serial Data Sender")
    print("="*40)
    print(f"Port: {args.port}")
    print(f"Baudrate: {args.baudrate}")
    print(f"Data type: {args.data_type}")
    print(f"Packet size: {args.packet_size} bytes")
    print(f"Interval: {args.interval} seconds")
    if args.pattern:
        print(f"Custom pattern: {args.pattern}")
    print("="*40)
    
    # Create and run sender
    sender = SerialDataSender(
        port=args.port,
        baudrate=args.baudrate,
        timeout=args.timeout,
        data_type=args.data_type,
        packet_size=args.packet_size,
        interval=args.interval,
        pattern=args.pattern
    )
    
    try:
        success = sender.run()
        if success:
            print("\n✅ Data sending completed successfully!")
            sys.exit(0)
        else:
            print("\n❌ Data sending failed!")
            sys.exit(1)
    except Exception as e:
        print(f"\n❌ Unexpected error: {e}")
        sys.exit(1)

if __name__ == '__main__':
    main()
