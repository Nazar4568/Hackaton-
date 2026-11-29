import { useState } from 'react';
import type { BookableRoomState } from '../../api/types';
import { useCurrentUser } from '../../hooks/useCurrentUser';
import { useMapState } from '../../hooks/useMapState';
import { useMyBookings } from '../../hooks/useMyBookings';
import { useNow } from '../../hooks/useNow';
import { useRoomSlots } from '../../hooks/useRoomSlots';
import { noiseWord } from '../../utils/format';
import { bookableStatusLine } from '../../utils/roomStatus';
import type { RoomInfo } from '../../utils/rooms';
import { sameDay, startOfDay } from '../../utils/time';
import BookingPicker from '../booking/BookingPicker';
import Skeleton from '../common/Skeleton';
import BaselineControl from '../staff/BaselineControl';
import InfoRow from './InfoRow';
import styles from './RoomPanel.module.css';

type Props = { room: RoomInfo; state: BookableRoomState | undefined };

export default function BookableRoomDetails({ room, state }: Props) {
  const now = useNow(15_000);
  const { isStaff } = useCurrentUser();
  const { bookings } = useMyBookings();
  const { focusBooking, consumeFocusBooking } = useMapState();
  const [day, setDay] = useState(() => startOfDay(now));

  // Slots are reloaded when the room state or my bookings change.
  const refreshKey = `${state?.status}:${bookings.map((b) => `${b.id}${b.state}${b.end}`).join(',')}`;
  const today = useRoomSlots(room.id, now, refreshKey);
  const isToday = sameDay(day, now);
  const other = useRoomSlots(isToday ? null : room.id, day, refreshKey);
  const picked = isToday ? today : other;

  const noise = noiseWord(state?.noise);

  return (
    <div className={styles.section}>
      {state && !today.loading ? (
        <p className={styles.status}>{bookableStatusLine(state.status, today.slots, now)}</p>
      ) : (
        <Skeleton height={28} width="70%" />
      )}
      <InfoRow label="Noise">{noise ?? '–'}</InfoRow>
      {isStaff ? (
        <BaselineControl roomId={room.id} />
      ) : (
        <BookingPicker
          roomId={room.id}
          day={day}
          onDayChange={setDay}
          taken={picked.slots}
          loading={picked.loading}
          now={now}
          focus={focusBooking}
          onFocused={consumeFocusBooking}
        />
      )}
    </div>
  );
}
