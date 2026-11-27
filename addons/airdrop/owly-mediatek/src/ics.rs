//! Decode the gen4m ICS byte stream. Only complete, FCS-free RX frames escape.

#[derive(Default)]
pub struct IcsStream {
    tail: Vec<u8>,
}

impl IcsStream {
    pub fn feed(&mut self, bytes: &[u8]) -> Vec<(Vec<u8>, i8)> {
        self.tail.extend_from_slice(bytes);
        let mut frames = Vec::new();
        let mut offset = 0;
        while self.tail.len() - offset >= 16 {
            let record = &self.tail[offset..];
            if record[..4] != [0x9a, 0xc9, 0xd9, 0x44] || record[4] != 1 {
                offset += 1;
                continue;
            }
            let length = u16::from_le_bytes([record[14], record[15]]) as usize;
            if record.len() < 16 + length {
                break;
            }
            let payload = &record[16..16 + length];
            match u16::from_le_bytes([record[12], record[13]]) {
                12 => frames.extend(parse_payload(payload)),
                0xa001
                    if (28..=2052).contains(&payload.len())
                        && payload[0] == 1
                        && payload[1] == 0
                        && payload[3] == 0 =>
                {
                    frames.push((payload[4..].to_vec(), payload[2] as i8));
                }
                _ => {}
            }
            offset += 16 + length;
        }
        self.tail.drain(..offset);
        frames
    }
}

fn parse_payload(record: &[u8]) -> Vec<(Vec<u8>, i8)> {
    let mut frames = Vec::new();
    if record.len() < 8 || u16::from_le_bytes([record[0], record[1]]) as usize != record.len() {
        return frames;
    }
    let mut offset = 8;
    let mut rssi = None;
    while offset + 4 <= record.len() {
        let kind = record[offset + 3];
        let size = match kind {
            0x08 => 40,
            0x20 => 80,
            0x28 => 96,
            0x10 | 0x38 => 120,
            _ => break,
        };
        let Some(block) = record.get(offset..offset + size) else {
            break;
        };
        offset += size;
        match kind {
            0x20 => rssi = Some(block[36] as i8),
            0x28 => {
                let length = u16::from_le_bytes([block[13], block[14]]) as usize;
                // Snapshots longer than 64 bytes cannot supply AWDL TLVs safely.
                if block[21] & 0x20 == 0 && (14..=68).contains(&length) {
                    if let Some(signal) = rssi {
                        frames.push((block[32..32 + length - 4].to_vec(), signal));
                    }
                }
                rssi = None;
            }
            _ => {}
        }
    }
    frames
}

#[cfg(test)]
mod tests {
    use super::*;

    fn record(length: u16, bad: bool) -> Vec<u8> {
        let mut bytes = vec![0; 16 + 8 + 80 + 96];
        bytes[..5].copy_from_slice(&[0x9a, 0xc9, 0xd9, 0x44, 1]);
        bytes[12] = 12;
        bytes[14..16].copy_from_slice(&184u16.to_le_bytes());
        bytes[16..18].copy_from_slice(&184u16.to_le_bytes());
        bytes[27] = 0x20;
        bytes[60] = (-42i8) as u8;
        bytes[107] = 0x28;
        bytes[117..119].copy_from_slice(&length.to_le_bytes());
        bytes[125] = if bad { 0x20 } else { 0 };
        bytes[136..160].fill(0xd0);
        bytes
    }

    #[test]
    fn every_split_reassembles_and_multiple_records_survive() {
        let good = record(28, false);
        for split in 0..good.len() {
            let mut stream = IcsStream::default();
            assert!(stream.feed(&good[..split]).is_empty());
            assert_eq!(stream.feed(&good[split..]), vec![(vec![0xd0; 24], -42)]);
        }
        let mut stream = IcsStream::default();
        let mut bytes = vec![1, 2, 3];
        bytes.extend_from_slice(&good);
        bytes.extend_from_slice(&good);
        assert_eq!(stream.feed(&bytes).len(), 2);
        assert!(stream.tail.is_empty());
    }

    #[test]
    fn full_host_frame_survives_every_split_and_invalid_version_is_rejected() {
        let mut record = vec![0; 16 + 4 + 1124];
        record[..5].copy_from_slice(&[0x9a, 0xc9, 0xd9, 0x44, 1]);
        record[12..14].copy_from_slice(&0xa001u16.to_le_bytes());
        record[14..16].copy_from_slice(&1128u16.to_le_bytes());
        record[16] = 1;
        record[18] = 0x80;
        record[20..].fill(0x55);
        for split in 0..record.len() {
            let mut stream = IcsStream::default();
            assert!(stream.feed(&record[..split]).is_empty());
            assert_eq!(
                stream.feed(&record[split..]),
                vec![(vec![0x55; 1124], -128)]
            );
        }
        record[16] = 2;
        assert!(IcsStream::default().feed(&record).is_empty());
        record[16] = 1;
        record[17] = 1;
        assert!(IcsStream::default().feed(&record).is_empty());
    }

    #[test]
    fn rejects_errors_truncation_and_malformed_blocks() {
        for bytes in [record(200, false), record(28, true), record(0, false)] {
            assert!(IcsStream::default().feed(&bytes).is_empty());
        }
        let mut bytes = record(28, false);
        bytes[27] = 0xff;
        assert!(IcsStream::default().feed(&bytes).is_empty());
        let mut bytes = record(28, false);
        bytes[12] = 0x10;
        assert!(IcsStream::default().feed(&bytes).is_empty());
    }
}
